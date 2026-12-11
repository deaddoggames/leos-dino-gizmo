#include "gizmo_audio.h"
#include "gizmo_config.h"
#include "gizmo_sd.h"

#include <Wire.h>
#include <ESP_I2S.h>
#include <FS.h>
#include <SD_MMC.h>
#include <math.h>
#include "es8311.h"

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

static I2SClass s_i2s;
static es8311_handle_t s_esHandle = nullptr;
static QueueHandle_t s_soundQueue = nullptr;
static volatile bool s_audioReady = false;
static volatile bool s_playing = false;
static volatile bool s_cancelRequested = false;
static volatile uint8_t s_volume = 82;
static volatile bool s_muted = false;

extern volatile bool g_sdCardMounted;

namespace {

constexpr size_t kChunkFrames = 256; // 16 ms @ 16 kHz

class SdAccessGuard {
public:
    explicit SdAccessGuard(uint32_t timeoutMs)
        : locked(gizmoSdLock(timeoutMs)) {}
    ~SdAccessGuard() {
        if (locked) gizmoSdUnlock();
    }
    bool ok() const { return locked; }
private:
    bool locked;
};

inline float clampf(float v, float lo, float hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}

inline int16_t floatToSample(float v) {
    v = clampf(v, -0.98f, 0.98f);
    return static_cast<int16_t>(v * 32760.0f);
}

uint32_t nextRand(uint32_t &state) {
    state = state * 1664525u + 1013904223u;
    return state;
}

float randBipolar(uint32_t &state) {
    uint32_t r = nextRand(state) >> 9;
    return (static_cast<float>(r) / 4194304.0f) - 1.0f;
}

float envelopeADSR(float t, float total, float attack, float decay) {
    if (t < attack) {
        return attack > 0.0f ? (t / attack) : 1.0f;
    }
    float rem = total - t;
    if (rem < decay) {
        return decay > 0.0f ? clampf(rem / decay, 0.0f, 1.0f) : 0.0f;
    }
    return 1.0f;
}

const char *soundToSdPath(SoundId id) {
    switch (id) {
        case SoundId::BOOT_CHIME:        return "/sfx/boot.wav";
        case SoundId::UI_BEEP:           return "/sfx/beep.wav";
        case SoundId::RADAR_PING:        return "/sfx/ping.wav";
        case SoundId::SHRINK_BEAM:       return "/sfx/shrink.wav";
        case SoundId::GROW_BEAM:         return "/sfx/grow.wav";
        case SoundId::GIZMO_ACTIVATE:    return "/sfx/activate.wav";
        case SoundId::DINO_TREX:         return "/dino/trex.wav";
        case SoundId::DINO_TRICERATOPS:  return "/dino/triceratops.wav";
        case SoundId::DINO_DIPLODOCUS:   return "/dino/diplodocus.wav";
        case SoundId::DINO_STEGOSAURUS:  return "/dino/stegosaurus.wav";
        case SoundId::DINO_RAPTOR:       return "/dino/raptor.wav";
        case SoundId::DINO_PTERANODON:   return "/dino/pteranodon.wav";
        case SoundId::DINO_ANKYLOSAURUS: return "/dino/ankylosaurus.wav";
        case SoundId::DINO_SPINOSAURUS:  return "/dino/spinosaurus.wav";
        default:                         return nullptr;
    }
}

void writeStereoFrames(const int16_t *stereoBuf, size_t frames) {
    s_i2s.write(reinterpret_cast<const uint8_t *>(stereoBuf), frames * 2 * sizeof(int16_t));
}

void writeSilence(size_t frames) {
    int16_t zeros[kChunkFrames * 2] = {0};
    while (frames > 0) {
        size_t n = frames > kChunkFrames ? kChunkFrames : frames;
        writeStereoFrames(zeros, n);
        frames -= n;
    }
}

bool tryPlaySdWav(const char *path) {
    if (!g_sdCardMounted || !path) return false;
    SdAccessGuard sdGuard(1500);
    if (!sdGuard.ok()) return false;
    uint32_t started = millis();
    if (!SD_MMC.exists(path)) return false;

    File f = SD_MMC.open(path, FILE_READ);
    if (!f) return false;
    size_t fileSize = f.size();
    if (fileSize < 12 || fileSize > 2 * 1024 * 1024) {
        f.close();
        return false;
    }

    uint8_t hdr[12];
    if (f.read(hdr, 12) != 12 || memcmp(hdr, "RIFF", 4) != 0 || memcmp(hdr + 8, "WAVE", 4) != 0) {
        f.close();
        return false;
    }

    uint16_t audioFormat = 0;
    uint16_t numChannels = 0;
    uint32_t sampleRate = 0;
    uint16_t bitsPerSample = 0;
    uint32_t dataSize = 0;
    bool foundData = false;

    while (f.available() >= 8) {
        if (millis() - started >= 1500) {
            f.close();
            Serial.printf("SD WAV: read timed out: %s\n", path);
            return false;
        }
        uint8_t chHdr[8];
        if (f.read(chHdr, 8) != 8) break;
        uint32_t chunkLen = chHdr[4] | (chHdr[5] << 8) | (chHdr[6] << 16) | (chHdr[7] << 24);
        if (memcmp(chHdr, "fmt ", 4) == 0 && chunkLen >= 16) {
            if (chunkLen > 1024) break;
            uint8_t fmt[16];
            if (f.read(fmt, 16) != 16) break;
            audioFormat = fmt[0] | (fmt[1] << 8);
            numChannels = fmt[2] | (fmt[3] << 8);
            sampleRate = fmt[4] | (fmt[5] << 8) | (fmt[6] << 16) | (fmt[7] << 24);
            bitsPerSample = fmt[14] | (fmt[15] << 8);
            if (chunkLen > 16) f.seek(f.position() + (chunkLen - 16));
        } else if (memcmp(chHdr, "data", 4) == 0) {
            dataSize = chunkLen;
            foundData = true;
            break;
        } else {
            f.seek(f.position() + chunkLen + (chunkLen & 1));
        }
    }

    if (!foundData || audioFormat != 1 || bitsPerSample != 16 ||
        (numChannels != 1 && numChannels != 2) || sampleRate != AUDIO_SAMPLE_RATE ||
        dataSize == 0 || dataSize > 2 * 1024 * 1024) {
        f.close();
        return false;
    }

    int16_t inBuf[kChunkFrames * 2];
    int16_t outBuf[kChunkFrames * 2];
    uint32_t bytesRemaining = dataSize;
    bool playbackStarted = false;

    while (bytesRemaining > 0 && !s_cancelRequested) {
        if (millis() - started >= 1500) {
            f.close();
            Serial.printf("SD WAV: playback timed out: %s\n", path);
            return playbackStarted;
        }
        size_t maxBytes = (numChannels == 1) ? (kChunkFrames * 2) : (kChunkFrames * 4);
        size_t toRead = bytesRemaining < maxBytes ? bytesRemaining : maxBytes;
        int got = f.read(reinterpret_cast<uint8_t *>(inBuf), toRead);
        if (got <= 0) {
            f.close();
            return playbackStarted;
        }
        playbackStarted = true;
        bytesRemaining -= got;

        size_t frames = got / (numChannels * sizeof(int16_t));
        for (size_t i = 0; i < frames; ++i) {
            if (numChannels == 1) {
                outBuf[i * 2] = inBuf[i];
                outBuf[i * 2 + 1] = inBuf[i];
            } else {
                outBuf[i * 2] = inBuf[i * 2];
                outBuf[i * 2 + 1] = inBuf[i * 2 + 1];
            }
        }
        writeStereoFrames(outBuf, frames);
    }

    f.close();
    if (s_cancelRequested) return playbackStarted;
    return bytesRemaining == 0;
}

void synthesizeSound(SoundId id) {
    float durationSec = 0.25f;
    switch (id) {
        case SoundId::BOOT_CHIME:        durationSec = 0.72f; break;
        case SoundId::UI_BEEP:           durationSec = 0.08f; break;
        case SoundId::RADAR_PING:        durationSec = 0.36f; break;
        case SoundId::SHRINK_BEAM:       durationSec = 0.95f; break;
        case SoundId::GROW_BEAM:         durationSec = 0.95f; break;
        case SoundId::GIZMO_ACTIVATE:    durationSec = 0.48f; break;
        case SoundId::DINO_TREX:         durationSec = 1.25f; break;
        case SoundId::DINO_TRICERATOPS:  durationSec = 1.00f; break;
        case SoundId::DINO_DIPLODOCUS:   durationSec = 1.30f; break;
        case SoundId::DINO_STEGOSAURUS:  durationSec = 0.90f; break;
        case SoundId::DINO_RAPTOR:       durationSec = 0.78f; break;
        case SoundId::DINO_PTERANODON:   durationSec = 0.85f; break;
        case SoundId::DINO_ANKYLOSAURUS: durationSec = 0.85f; break;
        case SoundId::DINO_SPINOSAURUS:  durationSec = 1.20f; break;
    }

    const size_t totalFrames = static_cast<size_t>(durationSec * AUDIO_SAMPLE_RATE);
    int16_t buf[kChunkFrames * 2];

    float phase1 = 0.0f;
    float phase2 = 0.0f;
    float phaseLfo = 0.0f;
    float lpState = 0.0f;
    float lpState2 = 0.0f;
    uint32_t rng = 0x13572468u ^ static_cast<uint32_t>(id) * 2654435761u;

    for (size_t offset = 0; offset < totalFrames && !s_cancelRequested; offset += kChunkFrames) {
        size_t n = (totalFrames - offset > kChunkFrames) ? kChunkFrames : (totalFrames - offset);
        for (size_t i = 0; i < n; ++i) {
            size_t idx = offset + i;
            float t = static_cast<float>(idx) / AUDIO_SAMPLE_RATE;
            float u = static_cast<float>(idx) / static_cast<float>(totalFrames);
            float sample = 0.0f;

            switch (id) {
                case SoundId::BOOT_CHIME: {
                    static constexpr float kNotes[4] = {523.25f, 659.25f, 783.99f, 1046.50f};
                    int noteIdx = static_cast<int>(u * 4.0f);
                    if (noteIdx > 3) noteIdx = 3;
                    float localT = t - noteIdx * (durationSec * 0.25f);
                    float localEnv = expf(-localT * 7.5f) * (1.0f - expf(-localT * 120.0f));
                    phase1 += kNotes[noteIdx] / AUDIO_SAMPLE_RATE;
                    phase2 += (kNotes[noteIdx] * 2.0f) / AUDIO_SAMPLE_RATE;
                    sample = (sinf(2.0f * M_PI * phase1) * 0.65f + sinf(2.0f * M_PI * phase2) * 0.2f) * localEnv;
                    break;
                }
                case SoundId::UI_BEEP: {
                    float freq = 1150.0f + 350.0f * u;
                    phase1 += freq / AUDIO_SAMPLE_RATE;
                    float env = envelopeADSR(t, durationSec, 0.005f, 0.04f);
                    sample = sinf(2.0f * M_PI * phase1) * env * 0.45f;
                    break;
                }
                case SoundId::RADAR_PING: {
                    float freq = 1320.0f - 220.0f * u;
                    phase1 += freq / AUDIO_SAMPLE_RATE;
                    float env = expf(-t * 9.0f) * (1.0f - expf(-t * 150.0f));
                    sample = sinf(2.0f * M_PI * phase1) * env * 0.6f;
                    break;
                }
                case SoundId::GIZMO_ACTIVATE: {
                    float freq = 440.0f + 880.0f * powf(u, 1.4f);
                    phaseLfo += 24.0f / AUDIO_SAMPLE_RATE;
                    float mod = 60.0f * sinf(2.0f * M_PI * phaseLfo);
                    phase1 += (freq + mod) / AUDIO_SAMPLE_RATE;
                    float env = envelopeADSR(t, durationSec, 0.02f, 0.14f);
                    sample = (sinf(2.0f * M_PI * phase1) * 0.6f + 0.25f * sinf(4.0f * M_PI * phase1)) * env;
                    break;
                }
                case SoundId::SHRINK_BEAM: {
                    // Iconic downward sci-fi shrink sweep with rapid shimmer
                    float baseFreq = 1900.0f * powf(0.08f, u);
                    phaseLfo += (28.0f - 18.0f * u) / AUDIO_SAMPLE_RATE;
                    float wob = sinf(2.0f * M_PI * phaseLfo) * (140.0f * (1.0f - 0.5f * u));
                    phase1 += (baseFreq + wob) / AUDIO_SAMPLE_RATE;
                    phase2 += ((baseFreq + wob) * 1.5f) / AUDIO_SAMPLE_RATE;
                    float env = envelopeADSR(t, durationSec, 0.02f, 0.18f);
                    sample = (sinf(2.0f * M_PI * phase1) * 0.60f + sinf(2.0f * M_PI * phase2) * 0.25f) * env;
                    break;
                }
                case SoundId::GROW_BEAM: {
                    // Rising power-up grow sweep with triumphant harmonic shimmer
                    float baseFreq = 150.0f * powf(11.5f, u);
                    phaseLfo += (10.0f + 22.0f * u) / AUDIO_SAMPLE_RATE;
                    float wob = sinf(2.0f * M_PI * phaseLfo) * (90.0f * (0.3f + 0.7f * u));
                    phase1 += (baseFreq + wob) / AUDIO_SAMPLE_RATE;
                    phase2 += ((baseFreq + wob) * 2.0f) / AUDIO_SAMPLE_RATE;
                    float env = envelopeADSR(t, durationSec, 0.03f, 0.16f);
                    sample = (sinf(2.0f * M_PI * phase1) * 0.58f + sinf(2.0f * M_PI * phase2) * 0.28f) * env;
                    break;
                }
                case SoundId::DINO_TREX: {
                    // Deep roaring growl: FM saw-like rumble + filtered noise breath
                    float f0 = 88.0f + 35.0f * sinf(u * M_PI) - 28.0f * u;
                    phaseLfo += 26.0f / AUDIO_SAMPLE_RATE;
                    float fm = 22.0f * sinf(2.0f * M_PI * phaseLfo);
                    phase1 += (f0 + fm) / AUDIO_SAMPLE_RATE;
                    if (phase1 >= 1.0f) phase1 -= 1.0f;
                    float saw = 2.0f * phase1 - 1.0f;
                    float noise = randBipolar(rng);
                    lpState += 0.16f * (noise - lpState);
                    float raw = saw * 0.65f + lpState * 0.75f;
                    lpState2 += 0.25f * (raw - lpState2);
                    float env = envelopeADSR(t, durationSec, 0.08f, 0.35f);
                    sample = tanhf(lpState2 * 1.9f) * env * 0.85f;
                    break;
                }
                case SoundId::DINO_TRICERATOPS: {
                    // Heavy horn-bellow + nasal grunt
                    float f0 = 125.0f - 40.0f * u + 12.0f * sinf(u * 4.0f * M_PI);
                    phase1 += f0 / AUDIO_SAMPLE_RATE;
                    if (phase1 >= 1.0f) phase1 -= 1.0f;
                    phase2 += (f0 * 2.01f) / AUDIO_SAMPLE_RATE;
                    if (phase2 >= 1.0f) phase2 -= 1.0f;
                    float brass = (2.0f * phase1 - 1.0f) * 0.55f + (2.0f * phase2 - 1.0f) * 0.35f;
                    float noise = randBipolar(rng);
                    lpState += 0.12f * ((brass + noise * 0.3f) - lpState);
                    float env = envelopeADSR(t, durationSec, 0.06f, 0.28f);
                    sample = tanhf(lpState * 1.7f) * env * 0.8f;
                    break;
                }
                case SoundId::DINO_DIPLODOCUS: {
                    // Giant resonant booming long-neck call
                    float f0 = 72.0f + 22.0f * sinf(u * M_PI);
                    phase1 += f0 / AUDIO_SAMPLE_RATE;
                    phase2 += (f0 * 1.5f) / AUDIO_SAMPLE_RATE;
                    float tone = sinf(2.0f * M_PI * phase1) * 0.7f + sinf(2.0f * M_PI * phase2) * 0.3f;
                    float noise = randBipolar(rng);
                    lpState += 0.06f * (noise - lpState);
                    float env = envelopeADSR(t, durationSec, 0.15f, 0.45f);
                    sample = tanhf((tone + lpState * 0.35f) * 1.5f) * env * 0.85f;
                    break;
                }
                case SoundId::DINO_STEGOSAURUS: {
                    // Mid-low rasp + tail-spike whoosh at the end
                    float f0 = 145.0f - 50.0f * u;
                    phase1 += f0 / AUDIO_SAMPLE_RATE;
                    if (phase1 >= 1.0f) phase1 -= 1.0f;
                    float noise = randBipolar(rng);
                    float whoosh = (u > 0.6f) ? sinf((u - 0.6f) / 0.4f * M_PI) * noise * 0.8f : 0.0f;
                    lpState += 0.18f * ((2.0f * phase1 - 1.0f) * 0.6f + noise * 0.25f - lpState);
                    float env = envelopeADSR(t, durationSec, 0.05f, 0.22f);
                    sample = tanhf((lpState + whoosh) * 1.6f) * env * 0.78f;
                    break;
                }
                case SoundId::DINO_RAPTOR: {
                    // Double sharp bark-chirp!
                    float pulse = (u < 0.42f) ? sinf((u / 0.42f) * M_PI)
                                : (u > 0.52f) ? sinf(((u - 0.52f) / 0.48f) * M_PI) : 0.0f;
                    float f0 = 620.0f + 380.0f * sinf(u * 12.0f);
                    phaseLfo += 42.0f / AUDIO_SAMPLE_RATE;
                    phase1 += (f0 + 90.0f * sinf(2.0f * M_PI * phaseLfo)) / AUDIO_SAMPLE_RATE;
                    float noise = randBipolar(rng) * 0.25f;
                    sample = tanhf((sinf(2.0f * M_PI * phase1) * 0.75f + noise) * 1.5f) * pulse * 0.75f;
                    break;
                }
                case SoundId::DINO_PTERANODON: {
                    // Soaring high screech-squawk
                    float f0 = 980.0f - 360.0f * u + 120.0f * sinf(u * 6.0f * M_PI);
                    phaseLfo += 35.0f / AUDIO_SAMPLE_RATE;
                    phase1 += (f0 + 70.0f * sinf(2.0f * M_PI * phaseLfo)) / AUDIO_SAMPLE_RATE;
                    if (phase1 >= 1.0f) phase1 -= 1.0f;
                    float squawk = (2.0f * phase1 - 1.0f) * 0.45f + sinf(2.0f * M_PI * phase1) * 0.45f;
                    float env = envelopeADSR(t, durationSec, 0.04f, 0.25f);
                    sample = tanhf((squawk + randBipolar(rng) * 0.15f) * 1.4f) * env * 0.72f;
                    break;
                }
                case SoundId::DINO_ANKYLOSAURUS: {
                    // Heavy thud impact + armored snort
                    float thudEnv = expf(-t * 14.0f);
                    float fThud = 110.0f * expf(-t * 8.0f) + 48.0f;
                    phase1 += fThud / AUDIO_SAMPLE_RATE;
                    float thud = sinf(2.0f * M_PI * phase1) * thudEnv * 0.85f;
                    float snortEnv = (u > 0.28f) ? envelopeADSR(t - 0.24f, durationSec - 0.24f, 0.04f, 0.2f) : 0.0f;
                    float noise = randBipolar(rng);
                    lpState += 0.14f * (noise - lpState);
                    phase2 += 105.0f / AUDIO_SAMPLE_RATE;
                    float snort = (sinf(2.0f * M_PI * phase2) * 0.5f + lpState * 0.7f) * snortEnv * 0.65f;
                    sample = tanhf((thud + snort) * 1.5f) * 0.82f;
                    break;
                }
                case SoundId::DINO_SPINOSAURUS: {
                    // Aquatic hiss + deep predator roar
                    float f0 = 96.0f + 42.0f * sinf(u * M_PI * 1.5f);
                    phaseLfo += 30.0f / AUDIO_SAMPLE_RATE;
                    phase1 += (f0 + 35.0f * sinf(2.0f * M_PI * phaseLfo)) / AUDIO_SAMPLE_RATE;
                    if (phase1 >= 1.0f) phase1 -= 1.0f;
                    float noise = randBipolar(rng);
                    lpState += 0.26f * (noise - lpState);
                    float env = envelopeADSR(t, durationSec, 0.07f, 0.32f);
                    sample = tanhf(((2.0f * phase1 - 1.0f) * 0.55f + lpState * 0.7f) * 1.8f) * env * 0.82f;
                    break;
                }
            }

            int16_t s = floatToSample(sample);
            buf[i * 2] = s;
            buf[i * 2 + 1] = s;
        }
        writeStereoFrames(buf, n);
    }
}

void audioTask(void *param) {
    (void)param;
    SoundId id;
    for (;;) {
        if (xQueueReceive(s_soundQueue, &id, portMAX_DELAY) == pdTRUE) {
            s_cancelRequested = false;
            if (!s_audioReady || s_muted || s_volume == 0) {
                continue;
            }
            s_playing = true;
            digitalWrite(AUDIO_PA_EN, HIGH);
            writeSilence(160); // 10ms wake settle
            if (!tryPlaySdWav(soundToSdPath(id))) {
                if (!s_cancelRequested) synthesizeSound(id);
            }
            writeSilence(320); // 20ms tail fade
            digitalWrite(AUDIO_PA_EN, LOW);
            s_playing = false;
        }
    }
}

bool initEs8311Codec() {
    s_esHandle = es8311_create(0, ES8311_ADDRRES_0);
    if (!s_esHandle) return false;

    const es8311_clock_config_t es_clk = {
        .mclk_inverted = false,
        .sclk_inverted = false,
        .mclk_from_mclk_pin = true,
        .mclk_frequency = AUDIO_SAMPLE_RATE * 256,
        .sample_frequency = AUDIO_SAMPLE_RATE
    };

    if (es8311_init(s_esHandle, &es_clk, ES8311_RESOLUTION_16, ES8311_RESOLUTION_16) != ESP_OK) return false;
    if (es8311_sample_frequency_config(s_esHandle, es_clk.mclk_frequency, es_clk.sample_frequency) != ESP_OK) return false;
    if (es8311_microphone_config(s_esHandle, false) != ESP_OK) return false;
    if (es8311_voice_volume_set(s_esHandle, s_volume, NULL) != ESP_OK) return false;
    return true;
}

} // namespace

bool gizmoAudioInit() {
    pinMode(AUDIO_PA_EN, OUTPUT);
    digitalWrite(AUDIO_PA_EN, LOW);

    s_i2s.setPins(AUDIO_I2S_BCLK, AUDIO_I2S_LRCK, AUDIO_I2S_DOUT, AUDIO_I2S_DIN, AUDIO_I2S_MCLK);
    if (!s_i2s.begin(I2S_MODE_STD, AUDIO_SAMPLE_RATE, I2S_DATA_BIT_WIDTH_16BIT,
                     I2S_SLOT_MODE_STEREO, I2S_STD_SLOT_BOTH)) {
        return false;
    }

    if (!initEs8311Codec()) {
        return false;
    }

    s_soundQueue = xQueueCreate(1, sizeof(SoundId));
    if (!s_soundQueue) return false;

    s_audioReady = true;
    xTaskCreatePinnedToCore(audioTask, "gizmo_audio", 6144, nullptr, 3, nullptr, 0);
    return true;
}

void gizmoAudioPlay(SoundId id) {
    if (!s_audioReady || !s_soundQueue) return;
    if (s_muted || s_volume == 0) return;
    s_cancelRequested = true;
    xQueueOverwrite(s_soundQueue, &id);
}

void gizmoAudioSetVolume(uint8_t volume, bool muted) {
    s_volume = volume > 100 ? 100 : volume;
    s_muted = muted;
    if (s_esHandle) {
        es8311_voice_volume_set(s_esHandle, s_muted ? 0 : s_volume, NULL);
    }
}

bool gizmoAudioIsPlaying() {
    return s_playing;
}
