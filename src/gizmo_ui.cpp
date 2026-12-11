#include "gizmo_ui.h"
#include "gizmo_audio.h"
#include "gizmo_sd.h"

#include <stdio.h>
#include <math.h>
#include <SD_MMC.h>
#include <vector>
#include <esp_heap_caps.h>

extern volatile bool g_sdCardMounted;

namespace {
GizmoSettings s_settings;
GizmoCallbacks s_cb;
GizmoTelemetry s_lastTelemetry = {};
GizmoTab s_activeTab = GizmoTab::WATCH;

// Persistent top & bottom chrome
lv_obj_t *s_root = nullptr;
lv_obj_t *s_topBadge = nullptr;
lv_obj_t *s_topTime = nullptr;
lv_obj_t *s_muteBtn = nullptr;
lv_obj_t *s_muteIcon = nullptr;
lv_obj_t *s_battLabel = nullptr;

lv_obj_t *s_tabContainers[4] = {nullptr};
lv_obj_t *s_dockBtns[4] = {nullptr};

// Tab 0: Watch Face
lv_obj_t *s_watchArc = nullptr;
lv_obj_t *s_watchTimeLabel = nullptr;
lv_obj_t *s_watchSecLabel = nullptr;
lv_obj_t *s_watchDateLabel = nullptr;
lv_obj_t *s_watchSizePill = nullptr;
lv_obj_t *s_watchSizeLabel = nullptr;
lv_obj_t *s_stepsLabel = nullptr;
lv_obj_t *s_motionBar = nullptr;
lv_obj_t *s_quickRoarLabel = nullptr;

// Tab 1: Shrink & Grow
lv_obj_t *s_shrinkRingOuter = nullptr;
lv_obj_t *s_shrinkRingInner = nullptr;
lv_obj_t *s_shrinkCore = nullptr;
lv_obj_t *s_shrinkCoreText = nullptr;
lv_obj_t *s_shrinkStateLabel = nullptr;
lv_obj_t *s_shrinkScaleLabel = nullptr;
bool s_isShrunk = false;
int32_t s_currentScalePct = 100;

// Tab 2: Dino Scanner & Field Guide
size_t s_dinoIdx = 0;
lv_obj_t *s_dinoIndexLabel = nullptr;
lv_obj_t *s_dinoCard = nullptr;
lv_obj_t *s_dinoCrest = nullptr;
lv_obj_t *s_dinoMonogram = nullptr;
lv_obj_t *s_dinoImage = nullptr;
lv_obj_t *s_dinoNameLabel = nullptr;
lv_obj_t *s_dinoNickLabel = nullptr;
lv_obj_t *s_dinoMetaLabel = nullptr;
lv_obj_t *s_dinoFactLabel = nullptr;
lv_obj_t *s_scanBar = nullptr;
lv_obj_t *s_scanStatusLabel = nullptr;
lv_obj_t *s_roarBtn = nullptr;

// Tab 3: Settings & Lab
lv_obj_t *s_brightValLabel = nullptr;
lv_obj_t *s_volValLabel = nullptr;
lv_obj_t *s_sleepBtnLabel = nullptr;
lv_obj_t *s_powerOffBtnLabel = nullptr;
lv_obj_t *s_clockSetLabel = nullptr;
lv_obj_t *s_hwInfoLabel = nullptr;
lv_obj_t *s_volSlider = nullptr;

uint32_t s_randomRoarIdx = 0;
bool s_powerOffConfirmed = false;

constexpr int32_t kBottomBezelInset = 20;

std::vector<DinoEntry> s_dinosaurs;
std::vector<char *> s_dinoOwnedStrings;
lv_image_dsc_t s_dinoPngDsc = {};
uint8_t *s_dinoPngData = nullptr;
char s_sdStatusText[96] = "SD Card: checking...";
volatile bool s_sdLoaderFinished = false;
volatile bool s_sdUiRefreshPending = false;
TaskHandle_t s_sdLoaderTask = nullptr;

char *duplicateDinoString(const char *text) {
    if (!text) text = "";
    size_t size = strlen(text) + 1;
    char *copy = static_cast<char *>(heap_caps_malloc(size, MALLOC_CAP_8BIT));
    if (!copy) return const_cast<char *>("");
    memcpy(copy, text, size);
    s_dinoOwnedStrings.push_back(copy);
    return copy;
}

uint32_t parseHexColor(const char *text, uint32_t fallback) {
    if (!text) return fallback;
    char *end = nullptr;
    unsigned long parsed = strtoul(text[0] == '#' ? text + 1 : text, &end, 16);
    return end && end != (text[0] == '#' ? text + 1 : text) ? static_cast<uint32_t>(parsed) : fallback;
}

SoundId parseDinoSound(const char *id) {
    if (!id) return SoundId::DINO_TREX;
    if (strcmp(id, "triceratops") == 0) return SoundId::DINO_TRICERATOPS;
    if (strcmp(id, "diplodocus") == 0) return SoundId::DINO_DIPLODOCUS;
    if (strcmp(id, "stegosaurus") == 0) return SoundId::DINO_STEGOSAURUS;
    if (strcmp(id, "raptor") == 0) return SoundId::DINO_RAPTOR;
    if (strcmp(id, "pteranodon") == 0) return SoundId::DINO_PTERANODON;
    if (strcmp(id, "ankylosaurus") == 0) return SoundId::DINO_ANKYLOSAURUS;
    if (strcmp(id, "spinosaurus") == 0) return SoundId::DINO_SPINOSAURUS;
    return SoundId::DINO_TREX;
}

size_t findJsonText(const char *json, size_t jsonSize,
                    size_t start, size_t end, const char *needle) {
    if (!json || !needle) return jsonSize;
    size_t needleSize = strlen(needle);
    if (needleSize == 0 || start > end || needleSize > end - start) return jsonSize;
    for (size_t i = start; i + needleSize <= end; ++i) {
        if (memcmp(json + i, needle, needleSize) == 0) return i;
    }
    return jsonSize;
}

bool jsonStringValue(const char *json, size_t jsonSize,
                     size_t objectStart, size_t objectEnd,
                     const char *key, char *out, size_t outSize,
                     const char *fallback) {
    if (!json || !key || !out || outSize == 0) return false;
    char needle[32];
    snprintf(needle, sizeof(needle), "\"%s\"", key);
    size_t keyPos = findJsonText(json, jsonSize, objectStart, objectEnd, needle);
    if (keyPos >= jsonSize) {
        strlcpy(out, fallback ? fallback : "", outSize);
        return false;
    }

    size_t pos = keyPos + strlen(needle);
    while (pos < objectEnd && json[pos] != ':') ++pos;
    ++pos;
    while (pos < objectEnd && (json[pos] == ' ' || json[pos] == '\t' || json[pos] == '\r' || json[pos] == '\n')) ++pos;
    if (pos >= objectEnd || json[pos] != '"') {
        strlcpy(out, fallback ? fallback : "", outSize);
        return false;
    }

    ++pos;
    size_t written = 0;
    while (pos < objectEnd && json[pos] != '"' && written + 1 < outSize) {
        if (json[pos] == '\\' && pos + 1 < objectEnd) {
            ++pos;
            char escaped = json[pos];
            if (escaped == 'n') escaped = '\n';
            else if (escaped == 'r') escaped = '\r';
            else if (escaped == 't') escaped = '\t';
            else if (escaped == 'u') {
                ++pos;
                while (pos + 3 < objectEnd && pos < jsonSize &&
                       json[pos] != '"' ) break;
            }
            out[written++] = escaped;
        } else {
            out[written++] = json[pos];
        }
        ++pos;
    }
    out[written] = '\0';
    return written > 0;
}

uint8_t *readSdFileBounded(const char *path, size_t maxSize, uint32_t timeoutMs,
                           size_t *outSize, char *statusText, size_t statusTextSize) {
    if (!g_sdCardMounted || !path || !outSize) return nullptr;
    *outSize = 0;
    if (!gizmoSdLock(timeoutMs)) {
        snprintf(statusText, statusTextSize, "SD Card: bus busy");
        return nullptr;
    }

    uint32_t started = millis();
    Serial.printf("SD read: checking %s\n", path);
    if (!SD_MMC.exists(path)) {
        snprintf(statusText, statusTextSize, "SD Card: file missing");
        gizmoSdUnlock();
        return nullptr;
    }

    File file = SD_MMC.open(path, FILE_READ);
    if (!file) {
        snprintf(statusText, statusTextSize, "SD Card: file open failed");
        gizmoSdUnlock();
        return nullptr;
    }

    size_t size = file.size();
    Serial.printf("SD read: opened %s size=%u\n", path, static_cast<unsigned>(size));
    if (size == 0 || size > maxSize) {
        file.close();
        snprintf(statusText, statusTextSize,
                 "SD Card: invalid file size (%u bytes)", static_cast<unsigned>(size));
        gizmoSdUnlock();
        return nullptr;
    }

    uint8_t *data = static_cast<uint8_t *>(
        heap_caps_malloc(size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (!data) {
        data = static_cast<uint8_t *>(heap_caps_malloc(size, MALLOC_CAP_8BIT));
    }
    if (!data) {
        file.close();
        snprintf(statusText, statusTextSize, "SD Card: out of memory");
        gizmoSdUnlock();
        return nullptr;
    }

    size_t offset = 0;
    while (offset < size) {
        if (millis() - started >= timeoutMs) {
            heap_caps_free(data);
            file.close();
            snprintf(statusText, statusTextSize, "SD Card: read timed out");
            gizmoSdUnlock();
            return nullptr;
        }

        size_t remaining = size - offset;
        size_t chunk = remaining > 512 ? 512 : remaining;
        int got = file.read(data + offset, chunk);
        if (got <= 0) {
            heap_caps_free(data);
            file.close();
            snprintf(statusText, statusTextSize, "SD Card: read failed");
            gizmoSdUnlock();
            return nullptr;
        }
        offset += static_cast<size_t>(got);
    }

    file.close();
    gizmoSdUnlock();
    *outSize = size;
    Serial.printf("SD read: loaded %s bytes=%u elapsed=%lu ms\n",
                  path, static_cast<unsigned>(size),
                  static_cast<unsigned long>(millis() - started));
    return data;
}

bool loadDinoDexFromSd() {
    if (!g_sdCardMounted) {
        snprintf(s_sdStatusText, sizeof(s_sdStatusText),
                 "SD Card: none (built-in data)");
        return false;
    }

    size_t size = 0;
    char *jsonData = reinterpret_cast<char *>(
        readSdFileBounded("/dino/dex.json", 128 * 1024, 1500,
                          &size, s_sdStatusText, sizeof(s_sdStatusText)));
    if (!jsonData) return false;

    char *json = static_cast<char *>(heap_caps_malloc(size + 1, MALLOC_CAP_8BIT));
    if (!json) {
        heap_caps_free(jsonData);
        snprintf(s_sdStatusText, sizeof(s_sdStatusText),
                 "SD Card: out of memory");
        return false;
    }
    memcpy(json, jsonData, size);
    heap_caps_free(jsonData);
    json[size] = '\0';
    Serial.println("Dino-Dex: copied JSON to app memory");

    std::vector<DinoEntry> loaded;
    loaded.reserve(64);
    size_t searchPos = 0;
    for (uint8_t i = 0; i < 64; ++i) {
        size_t idPos = findJsonText(json, size, searchPos, size, "\"id\"");
        if (idPos >= size) break;
        size_t objectStart = idPos;
        while (objectStart > 0 && json[objectStart] != '{') --objectStart;
        size_t objectEnd = idPos;
        while (objectEnd < size && json[objectEnd] != '}') ++objectEnd;
        if (objectStart >= objectEnd) break;

        char id[32] = "dino";
        char name[48] = "Unknown Dinosaur";
        char nickname[48] = "Mystery Creature";
        char era[48] = "Unknown Era";
        char diet[48] = "Unknown Diet";
        char sizeText[48] = "Unknown Size";
        char fact[160] = "No fact is available for this dinosaur.";
        char accentText[16] = "#40C4FF";
        char badgeText[16] = "#0D2433";
        char soundText[32] = "trex";
        jsonStringValue(json, size, objectStart, objectEnd, "id", id, sizeof(id), "dino");
        jsonStringValue(json, size, objectStart, objectEnd, "name", name, sizeof(name), "Unknown Dinosaur");
        jsonStringValue(json, size, objectStart, objectEnd, "nickname", nickname, sizeof(nickname), "Mystery Creature");
        jsonStringValue(json, size, objectStart, objectEnd, "era", era, sizeof(era), "Unknown Era");
        jsonStringValue(json, size, objectStart, objectEnd, "diet", diet, sizeof(diet), "Unknown Diet");
        jsonStringValue(json, size, objectStart, objectEnd, "size", sizeText, sizeof(sizeText), "Unknown Size");
        if (sizeText[0] == '\0') {
            jsonStringValue(json, size, objectStart, objectEnd, "sizeText", sizeText, sizeof(sizeText), "Unknown Size");
        }
        jsonStringValue(json, size, objectStart, objectEnd, "fact", fact, sizeof(fact), "No fact is available for this dinosaur.");
        jsonStringValue(json, size, objectStart, objectEnd, "accent", accentText, sizeof(accentText), "#40C4FF");
        jsonStringValue(json, size, objectStart, objectEnd, "badge", badgeText, sizeof(badgeText), "#0D2433");
        jsonStringValue(json, size, objectStart, objectEnd, "sound", soundText, sizeof(soundText), "trex");
        jsonStringValue(json, size, objectStart, objectEnd, "roar", soundText, sizeof(soundText), soundText);

        DinoEntry entry = {
            duplicateDinoString(id),
            duplicateDinoString(name),
            duplicateDinoString(nickname),
            duplicateDinoString(era),
            duplicateDinoString(diet),
            duplicateDinoString(sizeText),
            duplicateDinoString(fact),
            parseHexColor(accentText, 0x40C4FF),
            parseHexColor(badgeText, 0x0D2433),
            parseDinoSound(soundText)
        };
        loaded.push_back(entry);
        searchPos = objectEnd + 1;
    }
    heap_caps_free(json);

    if (loaded.empty()) {
        snprintf(s_sdStatusText, sizeof(s_sdStatusText),
                 "SD Card: no valid dinosaur entries");
        return false;
    }
    Serial.printf("Dino-Dex: constructed %u entries\n",
                  static_cast<unsigned>(loaded.size()));
    s_dinosaurs.swap(loaded);
    snprintf(s_sdStatusText, sizeof(s_sdStatusText),
             "SD Card: OK - %u dinosaurs loaded",
             static_cast<unsigned>(s_dinosaurs.size()));
    Serial.printf("Dino-Dex: loaded %u entries from SD card\n", static_cast<unsigned>(s_dinosaurs.size()));
    return true;
}

void sdLoaderTask(void *param) {
    (void)param;
    if (!loadDinoDexFromSd()) {
        Serial.println("Dino-Dex: using built-in dinosaur data");
    }
    s_sdLoaderFinished = true;
    s_sdUiRefreshPending = true;
    s_sdLoaderTask = nullptr;
    gizmoAudioPlay(SoundId::BOOT_CHIME);
    vTaskDelete(nullptr);
}

void sdLoaderSupervisorTask(void *param) {
    (void)param;
    uint32_t started = millis();
    while (!s_sdLoaderFinished && millis() - started < 5000) {
        vTaskDelay(pdMS_TO_TICKS(50));
    }

    if (!s_sdLoaderFinished) {
        g_sdCardMounted = false;
        snprintf(s_sdStatusText, sizeof(s_sdStatusText),
                 "SD Card: operation timed out");
        s_dinosaurs.clear();
        s_sdLoaderFinished = true;
        s_sdUiRefreshPending = true;
        Serial.println("Dino-Dex: SD operation timed out; using built-in data");
        gizmoAudioPlay(SoundId::BOOT_CHIME);
    }
    vTaskDelete(nullptr);
}

void startSdLoaderTasks() {
    s_sdLoaderFinished = false;
    s_sdUiRefreshPending = false;
    if (!g_sdCardMounted) {
        snprintf(s_sdStatusText, sizeof(s_sdStatusText),
                 "SD Card: none (built-in data)");
        s_sdLoaderFinished = true;
        s_sdUiRefreshPending = true;
        gizmoAudioPlay(SoundId::BOOT_CHIME);
        return;
    }

    snprintf(s_sdStatusText, sizeof(s_sdStatusText),
             "SD Card: loading...");
    xTaskCreatePinnedToCore(sdLoaderTask, "sd_dino_loader", 32768,
                            nullptr, 1, &s_sdLoaderTask, 1);
    xTaskCreatePinnedToCore(sdLoaderSupervisorTask, "sd_loader_watch",
                            4096, nullptr, 1, nullptr, 1);
}

size_t dinoCount() { return s_dinosaurs.empty() ? kDinoCount : s_dinosaurs.size(); }
const DinoEntry &dinoAt(size_t index) {
    if (s_dinosaurs.empty()) return kDinosaurs[index];
    return s_dinosaurs[index];
}

void styleCard(lv_obj_t *obj, uint32_t bgHex, uint32_t borderHex, int32_t radius = 18) {
    lv_obj_set_style_bg_color(obj, lv_color_hex(bgHex), 0);
    lv_obj_set_style_bg_opa(obj, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(obj, lv_color_hex(borderHex), 0);
    lv_obj_set_style_border_width(obj, 2, 0);
    lv_obj_set_style_radius(obj, radius, 0);
    lv_obj_set_style_pad_all(obj, 10, 0);
    lv_obj_remove_flag(obj, LV_OBJ_FLAG_SCROLLABLE);
}

void updateSizeBadges() {
    if (s_isShrunk) {
        lv_label_set_text(s_topBadge, "TINY MODE");
        lv_obj_set_style_text_color(s_topBadge, lv_color_hex(COL_AMBER_GOLD), 0);
        if (s_watchSizeLabel && s_watchSizePill) {
            lv_label_set_text(s_watchSizeLabel, "1% ANT SIZE");
            lv_obj_set_style_bg_color(s_watchSizePill, lv_color_hex(0x332200), 0);
            lv_obj_set_style_border_color(s_watchSizePill, lv_color_hex(COL_AMBER_GOLD), 0);
            lv_obj_set_style_text_color(s_watchSizeLabel, lv_color_hex(COL_AMBER_GOLD), 0);
        }
    } else {
        lv_label_set_text(s_topBadge, "LEO'S GIZMO");
        lv_obj_set_style_text_color(s_topBadge, lv_color_hex(COL_GIZMO_CYAN), 0);
        if (s_watchSizeLabel && s_watchSizePill) {
            lv_label_set_text(s_watchSizeLabel, "100% NORMAL");
            lv_obj_set_style_bg_color(s_watchSizePill, lv_color_hex(0x0B2B36), 0);
            lv_obj_set_style_border_color(s_watchSizePill, lv_color_hex(COL_GIZMO_CYAN), 0);
            lv_obj_set_style_text_color(s_watchSizeLabel, lv_color_hex(COL_GIZMO_CYAN), 0);
        }
    }
}

void refreshMuteButton() {
    if (!s_muteIcon || !s_muteBtn) return;
    if (s_settings.muted || s_settings.volume == 0) {
        lv_label_set_text(s_muteIcon, LV_SYMBOL_MUTE);
        lv_obj_set_style_text_color(s_muteIcon, lv_color_hex(COL_ALERT_CORAL), 0);
        lv_obj_set_style_border_color(s_muteBtn, lv_color_hex(COL_ALERT_CORAL), 0);
    } else {
        lv_label_set_text(s_muteIcon, LV_SYMBOL_VOLUME_MAX);
        lv_obj_set_style_text_color(s_muteIcon, lv_color_hex(COL_GIZMO_CYAN), 0);
        lv_obj_set_style_border_color(s_muteBtn, lv_color_hex(COL_GIZMO_TEAL), 0);
    }
}

void updateDinoCard() {
    const DinoEntry &d = dinoAt(s_dinoIdx);
    char idxBuf[32];
    snprintf(idxBuf, sizeof(idxBuf), "%u / %u  DINO-DEX",
             static_cast<unsigned>(s_dinoIdx + 1), static_cast<unsigned>(dinoCount()));
    lv_label_set_text(s_dinoIndexLabel, idxBuf);

    lv_obj_set_style_border_color(s_dinoCard, lv_color_hex(d.accentHex), 0);
    lv_obj_set_style_bg_color(s_dinoCrest, lv_color_hex(d.badgeBgHex), 0);
    lv_obj_set_style_border_color(s_dinoCrest, lv_color_hex(d.accentHex), 0);

    char mono[4] = {d.name[0], d.name[1] ? static_cast<char>(toupper(d.name[1])) : '\0', '\0'};
    lv_label_set_text(s_dinoMonogram, mono);
    lv_obj_set_style_text_color(s_dinoMonogram, lv_color_hex(d.accentHex), 0);
    lv_obj_t *oldImage = s_dinoImage;
    (void)oldImage;

    char imagePath[64];
    snprintf(imagePath, sizeof(imagePath), "/dino/%s.png", d.id);
    if (g_sdCardMounted && s_sdLoaderFinished) {
        size_t imageSize = 0;
        char imageStatus[96] = {};
        uint8_t *imageData = readSdFileBounded(
            imagePath, 512 * 1024, 750,
            &imageSize, imageStatus, sizeof(imageStatus));

        if (imageData) {
            if (s_dinoPngData) heap_caps_free(s_dinoPngData);
            s_dinoPngData = imageData;
            s_dinoPngDsc = {};
            s_dinoPngDsc.header.magic = LV_IMAGE_HEADER_MAGIC;
            s_dinoPngDsc.header.cf = LV_COLOR_FORMAT_RAW;
            s_dinoPngDsc.header.w = 68;
            s_dinoPngDsc.header.h = 68;
            s_dinoPngDsc.header.stride = 68 * 4;
            s_dinoPngDsc.data_size = imageSize;
            s_dinoPngDsc.data = s_dinoPngData;
            lv_image_cache_drop(&s_dinoPngDsc);
            lv_image_set_src(s_dinoImage, &s_dinoPngDsc);
            lv_obj_remove_flag(s_dinoImage, LV_OBJ_FLAG_HIDDEN);
            lv_obj_add_flag(s_dinoMonogram, LV_OBJ_FLAG_HIDDEN);
        } else {
            lv_obj_add_flag(s_dinoImage, LV_OBJ_FLAG_HIDDEN);
            lv_obj_remove_flag(s_dinoMonogram, LV_OBJ_FLAG_HIDDEN);
        }
    } else {
        lv_obj_add_flag(s_dinoImage, LV_OBJ_FLAG_HIDDEN);
        lv_obj_remove_flag(s_dinoMonogram, LV_OBJ_FLAG_HIDDEN);
    }

    lv_label_set_text(s_dinoNameLabel, d.name);
    lv_label_set_text(s_dinoNickLabel, d.nickname);
    lv_obj_set_style_text_color(s_dinoNickLabel, lv_color_hex(d.accentHex), 0);

    char metaBuf[128];
    snprintf(metaBuf, sizeof(metaBuf), "%s\n%s  |  %s", d.era, d.diet, d.sizeText);
    lv_label_set_text(s_dinoMetaLabel, metaBuf);

    lv_label_set_text(s_dinoFactLabel, d.fact);

    lv_obj_set_style_bg_color(s_roarBtn, lv_color_hex(d.badgeBgHex), 0);
    lv_obj_set_style_border_color(s_roarBtn, lv_color_hex(d.accentHex), 0);
    lv_obj_set_style_bg_color(s_scanBar, lv_color_hex(d.accentHex), LV_PART_INDICATOR);
    lv_bar_set_value(s_scanBar, 100, LV_ANIM_OFF);
    if (strstr(s_sdStatusText, "OK -") == nullptr &&
        strstr(s_sdStatusText, "checking") == nullptr) {
        lv_label_set_text(s_scanStatusLabel, s_sdStatusText);
    } else {
        lv_label_set_text(s_scanStatusLabel, "TARGET LOCKED - TAP ROAR OR SHAKE!");
    }
    lv_obj_set_style_text_color(s_scanStatusLabel, lv_color_hex(d.accentHex), 0);
}

// Animation callbacks
void animCoreSizeCb(void *var, int32_t v) {
    lv_obj_t *obj = static_cast<lv_obj_t *>(var);
    lv_obj_set_size(obj, v, v);
    lv_obj_center(obj);
}

void animScalePctCb(void *var, int32_t v) {
    (void)var;
    s_currentScalePct = v;
    char buf[40];
    if (v <= 5) {
        snprintf(buf, sizeof(buf), "SCALE: %d%% (1.5 cm!)", static_cast<int>(v));
    } else if (v >= 95) {
        snprintf(buf, sizeof(buf), "SCALE: %d%% (1.75 m)", static_cast<int>(v));
    } else {
        snprintf(buf, sizeof(buf), "SCALE: %d%%", static_cast<int>(v));
    }
    lv_label_set_text(s_shrinkScaleLabel, buf);
}

void animScanBarCb(void *var, int32_t v) {
    lv_bar_set_value(static_cast<lv_obj_t *>(var), v, LV_ANIM_OFF);
    if (v >= 100) {
        const DinoEntry &d = dinoAt(s_dinoIdx);
        char buf[64];
        snprintf(buf, sizeof(buf), "LOCKED: %s!", d.name);
        lv_label_set_text(s_scanStatusLabel, buf);
        lv_obj_set_style_text_color(s_scanStatusLabel, lv_color_hex(d.accentHex), 0);
    }
}

void triggerShrink(bool shrink) {
    s_isShrunk = shrink;
    updateSizeBadges();

    int32_t fromSize = shrink ? 116 : 30;
    int32_t toSize = shrink ? 30 : 116;
    int32_t fromPct = shrink ? 100 : 1;
    int32_t toPct = shrink ? 1 : 100;

    lv_anim_t a1;
    lv_anim_init(&a1);
    lv_anim_set_var(&a1, s_shrinkCore);
    lv_anim_set_exec_cb(&a1, animCoreSizeCb);
    lv_anim_set_values(&a1, fromSize, toSize);
    lv_anim_set_duration(&a1, 750);
    lv_anim_set_path_cb(&a1, lv_anim_path_ease_in_out);
    lv_anim_start(&a1);

    lv_anim_t a2;
    lv_anim_init(&a2);
    lv_anim_set_var(&a2, s_shrinkScaleLabel);
    lv_anim_set_exec_cb(&a2, animScalePctCb);
    lv_anim_set_values(&a2, fromPct, toPct);
    lv_anim_set_duration(&a2, 750);
    lv_anim_set_path_cb(&a2, lv_anim_path_ease_out);
    lv_anim_start(&a2);

    if (shrink) {
        lv_label_set_text(s_shrinkStateLabel, "TINY EXPLORER!");
        lv_obj_set_style_text_color(s_shrinkStateLabel, lv_color_hex(COL_AMBER_GOLD), 0);
        lv_obj_set_style_border_color(s_shrinkRingOuter, lv_color_hex(COL_AMBER_GOLD), 0);
        lv_obj_set_style_border_color(s_shrinkRingInner, lv_color_hex(COL_GIZMO_CYAN), 0);
        lv_obj_set_style_bg_color(s_shrinkCore, lv_color_hex(COL_AMBER_GOLD), 0);
        lv_label_set_text(s_shrinkCoreText, "1%");
        gizmoAudioPlay(SoundId::SHRINK_BEAM);
        if (s_cb.onTriggerScreenPulse) s_cb.onTriggerScreenPulse(COL_AMBER_GOLD);
    } else {
        lv_label_set_text(s_shrinkStateLabel, "FULL SIZE READY");
        lv_obj_set_style_text_color(s_shrinkStateLabel, lv_color_hex(COL_GIZMO_CYAN), 0);
        lv_obj_set_style_border_color(s_shrinkRingOuter, lv_color_hex(COL_GIZMO_CYAN), 0);
        lv_obj_set_style_border_color(s_shrinkRingInner, lv_color_hex(COL_DINO_GREEN), 0);
        lv_obj_set_style_bg_color(s_shrinkCore, lv_color_hex(COL_GIZMO_CYAN), 0);
        lv_label_set_text(s_shrinkCoreText, "100%");
        gizmoAudioPlay(SoundId::GROW_BEAM);
        if (s_cb.onTriggerScreenPulse) s_cb.onTriggerScreenPulse(COL_GIZMO_CYAN);
    }
}

void triggerDinoScan() {
    lv_label_set_text(s_scanStatusLabel, "SCANNING ERA SIGNATURES...");
    lv_obj_set_style_text_color(s_scanStatusLabel, lv_color_hex(COL_GIZMO_CYAN), 0);
    gizmoAudioPlay(SoundId::RADAR_PING);

    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, s_scanBar);
    lv_anim_set_exec_cb(&a, animScanBarCb);
    lv_anim_set_values(&a, 5, 100);
    lv_anim_set_duration(&a, 650);
    lv_anim_set_path_cb(&a, lv_anim_path_ease_out);
    lv_anim_start(&a);
}

void triggerCurrentDinoRoar() {
    const DinoEntry &d = dinoAt(s_dinoIdx);
    gizmoAudioPlay(d.roarSound);
    if (s_cb.onTriggerScreenPulse) s_cb.onTriggerScreenPulse(d.accentHex);
}

// Event handlers
void onDockBtnClick(lv_event_t *e) {
    uint8_t idx = static_cast<uint8_t>(reinterpret_cast<uintptr_t>(lv_event_get_user_data(e)));
    gizmoAudioPlay(SoundId::UI_BEEP);
    gizmoUiSwitchTab(static_cast<GizmoTab>(idx));
}

void onMuteClick(lv_event_t *e) {
    (void)e;
    s_settings.muted = !s_settings.muted;
    if (s_cb.onSetVolume) s_cb.onSetVolume(s_settings.volume, s_settings.muted);
    refreshMuteButton();
    if (!s_settings.muted) gizmoAudioPlay(SoundId::UI_BEEP);
}

void onQuickRoarClick(lv_event_t *e) {
    (void)e;
    s_randomRoarIdx = (s_randomRoarIdx + 1) % dinoCount();
    const DinoEntry &d = dinoAt(s_randomRoarIdx);
    lv_label_set_text(s_quickRoarLabel, d.name);
    gizmoAudioPlay(d.roarSound);
    if (s_cb.onTriggerScreenPulse) s_cb.onTriggerScreenPulse(d.accentHex);
}

void onWatchCoreClick(lv_event_t *e) {
    (void)e;
    gizmoAudioPlay(SoundId::GIZMO_ACTIVATE);
    if (s_cb.onTriggerScreenPulse) s_cb.onTriggerScreenPulse(COL_GIZMO_CYAN);
}

void onShrinkClick(lv_event_t *e) {
    (void)e;
    triggerShrink(true);
}

void onGrowClick(lv_event_t *e) {
    (void)e;
    triggerShrink(false);
}

void onPrevDinoClick(lv_event_t *e) {
    (void)e;
    s_dinoIdx = (s_dinoIdx == 0) ? (dinoCount() - 1) : (s_dinoIdx - 1);
    updateDinoCard();
    gizmoAudioPlay(SoundId::UI_BEEP);
}

void onNextDinoClick(lv_event_t *e) {
    (void)e;
    s_dinoIdx = (s_dinoIdx + 1) % dinoCount();
    updateDinoCard();
    gizmoAudioPlay(SoundId::UI_BEEP);
}

void onScanClick(lv_event_t *e) {
    (void)e;
    triggerDinoScan();
}

void onRoarClick(lv_event_t *e) {
    (void)e;
    triggerCurrentDinoRoar();
}

void onBrightnessChanged(lv_event_t *e) {
    lv_obj_t *slider = static_cast<lv_obj_t *>(lv_event_get_target(e));
    s_settings.brightness = static_cast<uint8_t>(lv_slider_get_value(slider));
    char buf[32];
    snprintf(buf, sizeof(buf), "Brightness: %u%%", static_cast<unsigned>((s_settings.brightness * 100) / 255));
    lv_label_set_text(s_brightValLabel, buf);
    if (s_cb.onSetBrightness) s_cb.onSetBrightness(s_settings.brightness);
}

void onVolumeChanged(lv_event_t *e) {
    lv_obj_t *slider = static_cast<lv_obj_t *>(lv_event_get_target(e));
    s_settings.volume = static_cast<uint8_t>(lv_slider_get_value(slider));
    if (s_settings.volume > 0 && s_settings.muted) {
        s_settings.muted = false;
        refreshMuteButton();
    }
    char buf[32];
    snprintf(buf, sizeof(buf), "Speaker Volume: %u%%", static_cast<unsigned>(s_settings.volume));
    lv_label_set_text(s_volValLabel, buf);
    if (s_cb.onSetVolume) s_cb.onSetVolume(s_settings.volume, s_settings.muted);
}

void onSleepCycleClick(lv_event_t *e) {
    (void)e;
    s_settings.sleepTimeoutIdx = (s_settings.sleepTimeoutIdx + 1) % 4;
    static const char *kLabels[4] = {"Auto-Sleep: 15 sec", "Auto-Sleep: 30 sec", "Auto-Sleep: 60 sec", "Auto-Sleep: Always On"};
    lv_label_set_text(s_sleepBtnLabel, kLabels[s_settings.sleepTimeoutIdx]);
    gizmoAudioPlay(SoundId::UI_BEEP);
}

void onRetrySdClick(lv_event_t *e) {
    (void)e;
    snprintf(s_sdStatusText, sizeof(s_sdStatusText),
             "SD Card: retrying...");
    lv_label_set_text(s_hwInfoLabel, s_sdStatusText);
    g_sdCardMounted = gizmoSdRetry();
    if (g_sdCardMounted) {
        Serial.println("SD Card: retry mounted");
        startSdLoaderTasks();
    } else {
        snprintf(s_sdStatusText, sizeof(s_sdStatusText),
                 "SD Card: retry failed");
        lv_label_set_text(s_hwInfoLabel, s_sdStatusText);
        Serial.println("SD Card: retry failed");
    }
    gizmoAudioPlay(SoundId::UI_BEEP);
}

void onPowerOffClick(lv_event_t *e) {
    (void)e;
    if (!s_powerOffConfirmed) {
        s_powerOffConfirmed = true;
        lv_label_set_text(s_powerOffBtnLabel, "CONFIRM POWER OFF");
        lv_obj_set_style_text_color(s_powerOffBtnLabel, lv_color_hex(COL_ALERT_CORAL), 0);
        gizmoAudioPlay(SoundId::UI_BEEP);
        return;
    }

    if (s_cb.onPowerOff) s_cb.onPowerOff();
}

void onRaiseWakeChanged(lv_event_t *e) {
    lv_obj_t *sw = static_cast<lv_obj_t *>(lv_event_get_target(e));
    s_settings.raiseToWake = lv_obj_has_state(sw, LV_STATE_CHECKED);
    gizmoAudioPlay(SoundId::UI_BEEP);
}

void onShakeRoarChanged(lv_event_t *e) {
    lv_obj_t *sw = static_cast<lv_obj_t *>(lv_event_get_target(e));
    s_settings.shakeToRoar = lv_obj_has_state(sw, LV_STATE_CHECKED);
    gizmoAudioPlay(SoundId::UI_BEEP);
}

void onAdjustClockClick(lv_event_t *e) {
    intptr_t code = reinterpret_cast<intptr_t>(lv_event_get_user_data(e));
    gizmoAudioPlay(SoundId::UI_BEEP);
    if (!s_cb.onAdjustRtc) return;
    switch (code) {
        case 1:  s_cb.onAdjustRtc(-1, 0, false); break;
        case 2:  s_cb.onAdjustRtc(+1, 0, false); break;
        case 3:  s_cb.onAdjustRtc(0, -1, false); break;
        case 4:  s_cb.onAdjustRtc(0, +1, false); break;
        case 5:  s_cb.onAdjustRtc(0, 0, true);   break;
    }
}

lv_obj_t *makeGizmoButton(lv_obj_t *parent, int32_t w, int32_t h, uint32_t bgHex, uint32_t borderHex,
                          const char *text, const lv_font_t *font, lv_event_cb_t cb, void *userData = nullptr) {
    lv_obj_t *btn = lv_button_create(parent);
    lv_obj_set_size(btn, w, h);
    lv_obj_set_style_bg_color(btn, lv_color_hex(bgHex), 0);
    lv_obj_set_style_bg_color(btn, lv_color_hex(borderHex), LV_STATE_PRESSED);
    lv_obj_set_style_border_color(btn, lv_color_hex(borderHex), 0);
    lv_obj_set_style_border_width(btn, 2, 0);
    lv_obj_set_style_radius(btn, 16, 0);
    lv_obj_set_style_shadow_width(btn, 0, 0);
    lv_obj_remove_flag(btn, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *lbl = lv_label_create(btn);
    lv_label_set_text(lbl, text);
    lv_obj_set_style_text_font(lbl, font, 0);
    lv_obj_set_style_text_color(lbl, lv_color_hex(COL_TEXT_BRIGHT), 0);
    lv_obj_center(lbl);

    if (cb) lv_obj_add_event_cb(btn, cb, LV_EVENT_CLICKED, userData);
    return btn;
}

void buildTopBar() {
    lv_obj_t *bar = lv_obj_create(s_root);
    lv_obj_set_pos(bar, 0, 0);
    lv_obj_set_size(bar, GIZMO_SCREEN_W, 44);
    lv_obj_set_style_bg_color(bar, lv_color_hex(0x081620), 0);
    lv_obj_set_style_border_side(bar, LV_BORDER_SIDE_BOTTOM, 0);
    lv_obj_set_style_border_color(bar, lv_color_hex(COL_GIZMO_TEAL), 0);
    lv_obj_set_style_border_width(bar, 2, 0);
    lv_obj_set_style_radius(bar, 0, 0);
    lv_obj_set_style_pad_all(bar, 0, 0);
    lv_obj_remove_flag(bar, LV_OBJ_FLAG_SCROLLABLE);

    s_topBadge = lv_label_create(bar);
    lv_label_set_text(s_topBadge, "LEO'S GIZMO");
    lv_obj_set_style_text_font(s_topBadge, &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_color(s_topBadge, lv_color_hex(COL_GIZMO_CYAN), 0);
    lv_obj_align(s_topBadge, LV_ALIGN_LEFT_MID, 56, 0);

    s_topTime = lv_label_create(bar);
    lv_label_set_text(s_topTime, "12:00");
    lv_obj_set_style_text_font(s_topTime, &lv_font_montserrat_16, 0);
    lv_obj_set_style_text_color(s_topTime, lv_color_hex(COL_TEXT_BRIGHT), 0);
    lv_obj_align(s_topTime, LV_ALIGN_CENTER, 12, 0);
    lv_obj_add_flag(s_topTime, LV_OBJ_FLAG_HIDDEN);

    s_muteBtn = lv_button_create(bar);
    lv_obj_set_size(s_muteBtn, 36, 30);
    lv_obj_align(s_muteBtn, LV_ALIGN_RIGHT_MID, -102, 0);
    lv_obj_set_style_bg_color(s_muteBtn, lv_color_hex(COL_PANEL_CARD), 0);
    lv_obj_set_style_border_width(s_muteBtn, 1, 0);
    lv_obj_set_style_radius(s_muteBtn, 8, 0);
    lv_obj_set_style_shadow_width(s_muteBtn, 0, 0);
    lv_obj_add_event_cb(s_muteBtn, onMuteClick, LV_EVENT_CLICKED, nullptr);

    s_muteIcon = lv_label_create(s_muteBtn);
    lv_obj_set_style_text_font(s_muteIcon, &lv_font_montserrat_14, 0);
    lv_obj_center(s_muteIcon);
    refreshMuteButton();

    s_battLabel = lv_label_create(bar);
    lv_label_set_text(s_battLabel, "100%");
    lv_obj_set_style_text_font(s_battLabel, &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_color(s_battLabel, lv_color_hex(COL_DINO_GREEN), 0);
    lv_obj_align(s_battLabel, LV_ALIGN_RIGHT_MID, -56, 0);
}

void buildDock() {
    lv_obj_t *dock = lv_obj_create(s_root);
    lv_obj_set_pos(dock, 0, 426);
    lv_obj_set_size(dock, GIZMO_SCREEN_W, 76);
    lv_obj_set_style_bg_color(dock, lv_color_hex(0x081620), 0);
    lv_obj_set_style_border_side(dock, LV_BORDER_SIDE_TOP, 0);
    lv_obj_set_style_border_color(dock, lv_color_hex(COL_GIZMO_TEAL), 0);
    lv_obj_set_style_border_width(dock, 2, 0);
    lv_obj_set_style_radius(dock, 0, 0);
    lv_obj_set_style_pad_all(dock, 6, 0);
    lv_obj_remove_flag(dock, LV_OBJ_FLAG_SCROLLABLE);

    static const char *kIcons[4] = {LV_SYMBOL_HOME, LV_SYMBOL_REFRESH, LV_SYMBOL_EYE_OPEN, LV_SYMBOL_SETTINGS};
    static const char *kNames[4] = {"WATCH", "SHRINK", "DINO", "LAB"};

    for (uint8_t i = 0; i < 4; ++i) {
        lv_obj_t *btn = lv_button_create(dock);
        static const int32_t kDockButtonPositions[4] = {20, 112, 204, 296};
        int32_t dockX = kDockButtonPositions[i];
        lv_obj_set_pos(btn, dockX, 2);
        lv_obj_set_size(btn, 88, 60);
        lv_obj_set_style_radius(btn, 14, 0);
        lv_obj_set_style_shadow_width(btn, 0, 0);
        lv_obj_set_style_border_width(btn, 2, 0);
        lv_obj_remove_flag(btn, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_add_event_cb(btn, onDockBtnClick, LV_EVENT_CLICKED, reinterpret_cast<void *>(static_cast<uintptr_t>(i)));

        lv_obj_t *ic = lv_label_create(btn);
        lv_label_set_text(ic, kIcons[i]);
        lv_obj_set_style_text_font(ic, &lv_font_montserrat_18, 0);
        lv_obj_set_style_text_color(ic, lv_color_hex(COL_TEXT_BRIGHT), 0);
        lv_obj_align(ic, LV_ALIGN_TOP_MID, 0, 4);

        lv_obj_t *tx = lv_label_create(btn);
        lv_label_set_text(tx, kNames[i]);
        lv_obj_set_style_text_font(tx, &lv_font_montserrat_12, 0);
        lv_obj_set_style_text_color(tx, lv_color_hex(COL_TEXT_BRIGHT), 0);
        lv_obj_align(tx, LV_ALIGN_BOTTOM_MID, 0, -2);

        s_dockBtns[i] = btn;
    }
}

void buildWatchTab(lv_obj_t *parent) {
    // Central Gizmo Core Arc
    s_watchArc = lv_arc_create(parent);
    lv_obj_set_size(s_watchArc, 242, 242);
    lv_obj_align(s_watchArc, LV_ALIGN_TOP_MID, 0, 10);
    lv_arc_set_rotation(s_watchArc, 270);
    lv_arc_set_bg_angles(s_watchArc, 0, 360);
    lv_arc_set_range(s_watchArc, 0, 59);
    lv_arc_set_value(s_watchArc, 0);
    lv_obj_remove_style(s_watchArc, nullptr, LV_PART_KNOB);
    lv_obj_remove_flag(s_watchArc, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_arc_width(s_watchArc, 12, LV_PART_MAIN);
    lv_obj_set_style_arc_width(s_watchArc, 12, LV_PART_INDICATOR);
    lv_obj_set_style_arc_color(s_watchArc, lv_color_hex(0x0E2B38), LV_PART_MAIN);
    lv_obj_set_style_arc_color(s_watchArc, lv_color_hex(COL_GIZMO_CYAN), LV_PART_INDICATOR);

    // Tappable inner core button
    lv_obj_t *coreHit = lv_button_create(parent);
    lv_obj_set_size(coreHit, 198, 198);
    lv_obj_align(coreHit, LV_ALIGN_TOP_MID, 0, 32);
    lv_obj_set_style_radius(coreHit, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(coreHit, lv_color_hex(COL_PANEL_DARK), 0);
    lv_obj_set_style_bg_color(coreHit, lv_color_hex(0x13384A), LV_STATE_PRESSED);
    lv_obj_set_style_border_color(coreHit, lv_color_hex(COL_GIZMO_TEAL), 0);
    lv_obj_set_style_border_width(coreHit, 2, 0);
    lv_obj_set_style_shadow_width(coreHit, 0, 0);
    lv_obj_remove_flag(coreHit, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_event_cb(coreHit, onWatchCoreClick, LV_EVENT_CLICKED, nullptr);

    lv_obj_t *museumLbl = lv_label_create(coreHit);
    lv_label_set_text(museumLbl, "MUSEUM GIZMO");
    lv_obj_set_style_text_font(museumLbl, &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_color(museumLbl, lv_color_hex(COL_GIZMO_CYAN), 0);
    lv_obj_align(museumLbl, LV_ALIGN_TOP_MID, 0, 20);

    s_watchTimeLabel = lv_label_create(coreHit);
    lv_label_set_text(s_watchTimeLabel, "12:00");
    lv_obj_set_style_text_font(s_watchTimeLabel, &lv_font_montserrat_48, 0);
    lv_obj_set_style_text_color(s_watchTimeLabel, lv_color_hex(COL_TEXT_BRIGHT), 0);
    lv_obj_align(s_watchTimeLabel, LV_ALIGN_CENTER, 0, -10);

    s_watchSecLabel = lv_label_create(coreHit);
    lv_label_set_text(s_watchSecLabel, ":00");
    lv_obj_set_style_text_font(s_watchSecLabel, &lv_font_montserrat_18, 0);
    lv_obj_set_style_text_color(s_watchSecLabel, lv_color_hex(COL_AMBER_GOLD), 0);
    lv_obj_align(s_watchSecLabel, LV_ALIGN_CENTER, 0, 26);

    s_watchDateLabel = lv_label_create(coreHit);
    lv_label_set_text(s_watchDateLabel, "SUN 06 DEC");
    lv_obj_set_style_text_font(s_watchDateLabel, &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_color(s_watchDateLabel, lv_color_hex(COL_TEXT_DIM), 0);
    lv_obj_align(s_watchDateLabel, LV_ALIGN_BOTTOM_MID, 0, -28);

    s_watchSizePill = lv_obj_create(coreHit);
    lv_obj_set_size(s_watchSizePill, 114, 24);
    lv_obj_align(s_watchSizePill, LV_ALIGN_BOTTOM_MID, 0, -2);
    lv_obj_set_style_radius(s_watchSizePill, 12, 0);
    lv_obj_set_style_border_width(s_watchSizePill, 1, 0);
    lv_obj_set_style_pad_all(s_watchSizePill, 0, 0);
    lv_obj_remove_flag(s_watchSizePill, LV_OBJ_FLAG_SCROLLABLE);

    s_watchSizeLabel = lv_label_create(s_watchSizePill);
    lv_obj_set_style_text_font(s_watchSizeLabel, &lv_font_montserrat_12, 0);
    lv_obj_center(s_watchSizeLabel);
    updateSizeBadges();

    // Left Card: Explorer Steps & Live Motion
    lv_obj_t *stepCard = lv_obj_create(parent);
    lv_obj_set_pos(stepCard, 12, 264);
    lv_obj_set_size(stepCard, 188, 106);
    styleCard(stepCard, COL_PANEL_CARD, COL_GIZMO_TEAL, 18);

    lv_obj_t *stepTitle = lv_label_create(stepCard);
    lv_label_set_text(stepTitle, LV_SYMBOL_GPS " EXPLORER");
    lv_obj_set_style_text_font(stepTitle, &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_color(stepTitle, lv_color_hex(COL_GIZMO_CYAN), 0);
    lv_obj_align(stepTitle, LV_ALIGN_TOP_LEFT, 0, 0);

    s_stepsLabel = lv_label_create(stepCard);
    lv_label_set_text(s_stepsLabel, "0 steps");
    lv_obj_set_style_text_font(s_stepsLabel, &lv_font_montserrat_22, 0);
    lv_obj_set_style_text_color(s_stepsLabel, lv_color_hex(COL_TEXT_BRIGHT), 0);
    lv_obj_align(s_stepsLabel, LV_ALIGN_LEFT_MID, 0, -2);

    s_motionBar = lv_bar_create(stepCard);
    lv_obj_set_size(s_motionBar, 162, 12);
    lv_obj_align(s_motionBar, LV_ALIGN_BOTTOM_MID, 0, -2);
    lv_bar_set_range(s_motionBar, 0, 100);
    lv_bar_set_value(s_motionBar, 10, LV_ANIM_OFF);
    lv_obj_set_style_bg_color(s_motionBar, lv_color_hex(0x06151C), LV_PART_MAIN);
    lv_obj_set_style_bg_color(s_motionBar, lv_color_hex(COL_DINO_GREEN), LV_PART_INDICATOR);
    lv_obj_set_style_radius(s_motionBar, 6, LV_PART_MAIN);
    lv_obj_set_style_radius(s_motionBar, 6, LV_PART_INDICATOR);

    // Right Card: Quick Shake/Tap Dino Roar
    lv_obj_t *roarCard = lv_button_create(parent);
    lv_obj_set_pos(roarCard, 210, 264);
    lv_obj_set_size(roarCard, 188, 106);
    styleCard(roarCard, 0x261B07, COL_AMBER_GOLD, 18);
    lv_obj_set_style_bg_color(roarCard, lv_color_hex(0x47320A), LV_STATE_PRESSED);
    lv_obj_set_style_shadow_width(roarCard, 0, 0);
    lv_obj_add_event_cb(roarCard, onQuickRoarClick, LV_EVENT_CLICKED, nullptr);

    lv_obj_t *roarTitle = lv_label_create(roarCard);
    lv_label_set_text(roarTitle, LV_SYMBOL_AUDIO " SHAKE OR TAP");
    lv_obj_set_style_text_font(roarTitle, &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_color(roarTitle, lv_color_hex(COL_AMBER_GOLD), 0);
    lv_obj_align(roarTitle, LV_ALIGN_TOP_MID, 0, 0);

    lv_obj_t *roarBig = lv_label_create(roarCard);
    lv_label_set_text(roarBig, "DINO ROAR!");
    lv_obj_set_style_text_font(roarBig, &lv_font_montserrat_20, 0);
    lv_obj_set_style_text_color(roarBig, lv_color_hex(COL_TEXT_BRIGHT), 0);
    lv_obj_align(roarBig, LV_ALIGN_CENTER, 0, 2);

    s_quickRoarLabel = lv_label_create(roarCard);
    lv_label_set_text(s_quickRoarLabel, "Ready for adventure");
    lv_obj_set_style_text_font(s_quickRoarLabel, &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_color(s_quickRoarLabel, lv_color_hex(COL_AMBER_GOLD), 0);
    lv_obj_align(s_quickRoarLabel, LV_ALIGN_BOTTOM_MID, 0, -2);
}

void buildShrinkTab(lv_obj_t *parent) {
    lv_obj_t *title = lv_label_create(parent);
    lv_label_set_text(title, "SIZE-O-MATIC RAY");
    lv_obj_set_style_text_font(title, &lv_font_montserrat_22, 0);
    lv_obj_set_style_text_color(title, lv_color_hex(COL_GIZMO_CYAN), 0);
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 12);

    s_shrinkStateLabel = lv_label_create(parent);
    lv_label_set_text(s_shrinkStateLabel, "FULL SIZE READY");
    lv_obj_set_style_text_font(s_shrinkStateLabel, &lv_font_montserrat_16, 0);
    lv_obj_set_style_text_color(s_shrinkStateLabel, lv_color_hex(COL_TEXT_DIM), 0);
    lv_obj_align(s_shrinkStateLabel, LV_ALIGN_TOP_MID, 0, 42);

    // Energy chamber
    s_shrinkRingOuter = lv_obj_create(parent);
    lv_obj_set_size(s_shrinkRingOuter, 198, 198);
    lv_obj_align(s_shrinkRingOuter, LV_ALIGN_TOP_MID, 0, 72);
    lv_obj_set_style_radius(s_shrinkRingOuter, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(s_shrinkRingOuter, lv_color_hex(0x071721), 0);
    lv_obj_set_style_border_color(s_shrinkRingOuter, lv_color_hex(COL_GIZMO_CYAN), 0);
    lv_obj_set_style_border_width(s_shrinkRingOuter, 3, 0);
    lv_obj_remove_flag(s_shrinkRingOuter, LV_OBJ_FLAG_SCROLLABLE);

    s_shrinkRingInner = lv_obj_create(s_shrinkRingOuter);
    lv_obj_set_size(s_shrinkRingInner, 152, 152);
    lv_obj_center(s_shrinkRingInner);
    lv_obj_set_style_radius(s_shrinkRingInner, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(s_shrinkRingInner, lv_color_hex(0x0B2330), 0);
    lv_obj_set_style_border_color(s_shrinkRingInner, lv_color_hex(COL_DINO_GREEN), 0);
    lv_obj_set_style_border_width(s_shrinkRingInner, 2, 0);
    lv_obj_remove_flag(s_shrinkRingInner, LV_OBJ_FLAG_SCROLLABLE);

    s_shrinkCore = lv_obj_create(s_shrinkRingInner);
    lv_obj_set_size(s_shrinkCore, 116, 116);
    lv_obj_center(s_shrinkCore);
    lv_obj_set_style_radius(s_shrinkCore, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(s_shrinkCore, lv_color_hex(COL_GIZMO_CYAN), 0);
    lv_obj_set_style_border_width(s_shrinkCore, 0, 0);
    lv_obj_remove_flag(s_shrinkCore, LV_OBJ_FLAG_SCROLLABLE);

    s_shrinkCoreText = lv_label_create(s_shrinkCore);
    lv_label_set_text(s_shrinkCoreText, "100%");
    lv_obj_set_style_text_font(s_shrinkCoreText, &lv_font_montserrat_18, 0);
    lv_obj_set_style_text_color(s_shrinkCoreText, lv_color_hex(COL_BG_DEEP), 0);
    lv_obj_center(s_shrinkCoreText);

    s_shrinkScaleLabel = lv_label_create(parent);
    lv_label_set_text(s_shrinkScaleLabel, "SCALE: 100% (1.75 m)");
    lv_obj_set_style_text_font(s_shrinkScaleLabel, &lv_font_montserrat_16, 0);
    lv_obj_set_style_text_color(s_shrinkScaleLabel, lv_color_hex(COL_TEXT_BRIGHT), 0);
    lv_obj_align(s_shrinkScaleLabel, LV_ALIGN_TOP_MID, 0, 276);

    lv_obj_t *btnShrink = makeGizmoButton(parent, 184, 68, 0x0B2C38, COL_GIZMO_CYAN,
                                          "SHRINK!", &lv_font_montserrat_22, onShrinkClick);
    lv_obj_set_pos(btnShrink, 20, 306);

    lv_obj_t *btnGrow = makeGizmoButton(parent, 184, 68, 0x302106, COL_AMBER_GOLD,
                                        "GROW!", &lv_font_montserrat_22, onGrowClick);
    lv_obj_set_pos(btnGrow, 206, 306);
}

void buildScannerTab(lv_obj_t *parent) {
    // Top navigation bar inside Dino-Dex
    makeGizmoButton(parent, 76, 40, COL_PANEL_CARD, COL_GIZMO_TEAL,
                    LV_SYMBOL_LEFT, &lv_font_montserrat_18, onPrevDinoClick);
    lv_obj_set_pos(lv_obj_get_child(parent, 0), 14, 8);

    s_dinoIndexLabel = lv_label_create(parent);
    lv_label_set_text(s_dinoIndexLabel, "1 / 8  DINO-DEX");
    lv_obj_set_style_text_font(s_dinoIndexLabel, &lv_font_montserrat_16, 0);
    lv_obj_set_style_text_color(s_dinoIndexLabel, lv_color_hex(COL_GIZMO_CYAN), 0);
    lv_obj_align(s_dinoIndexLabel, LV_ALIGN_TOP_MID, 0, 18);

    lv_obj_t *nextBtn = makeGizmoButton(parent, 76, 40, COL_PANEL_CARD, COL_GIZMO_TEAL,
                                        LV_SYMBOL_RIGHT, &lv_font_montserrat_18, onNextDinoClick);
    lv_obj_set_pos(nextBtn, 320, 8);

    // Dino Card
    s_dinoCard = lv_obj_create(parent);
    lv_obj_set_pos(s_dinoCard, 14, 56);
    lv_obj_set_size(s_dinoCard, 382, 240);
    styleCard(s_dinoCard, COL_PANEL_DARK, COL_GIZMO_CYAN, 20);
    lv_obj_set_style_pad_all(s_dinoCard, 14, 0);

    s_dinoCrest = lv_obj_create(s_dinoCard);
    lv_obj_set_pos(s_dinoCrest, 0, 0);
    lv_obj_set_size(s_dinoCrest, 74, 74);
    lv_obj_set_style_radius(s_dinoCrest, 18, 0);
    lv_obj_set_style_border_width(s_dinoCrest, 2, 0);
    lv_obj_remove_flag(s_dinoCrest, LV_OBJ_FLAG_SCROLLABLE);

    s_dinoMonogram = lv_label_create(s_dinoCrest);
    lv_label_set_text(s_dinoMonogram, "TY");
    lv_obj_set_style_text_font(s_dinoMonogram, &lv_font_montserrat_28, 0);
    lv_obj_center(s_dinoMonogram);

    s_dinoImage = lv_image_create(s_dinoCrest);
    lv_obj_set_size(s_dinoImage, 68, 68);
    lv_obj_center(s_dinoImage);
    lv_image_set_inner_align(s_dinoImage, LV_IMAGE_ALIGN_CONTAIN);
    lv_obj_add_flag(s_dinoImage, LV_OBJ_FLAG_HIDDEN);

    s_dinoNameLabel = lv_label_create(s_dinoCard);
    lv_obj_set_pos(s_dinoNameLabel, 88, 0);
    lv_obj_set_width(s_dinoNameLabel, 264);
    lv_label_set_long_mode(s_dinoNameLabel, LV_LABEL_LONG_DOT);
    lv_obj_set_style_text_font(s_dinoNameLabel, &lv_font_montserrat_22, 0);
    lv_obj_set_style_text_color(s_dinoNameLabel, lv_color_hex(COL_TEXT_BRIGHT), 0);

    s_dinoNickLabel = lv_label_create(s_dinoCard);
    lv_obj_set_pos(s_dinoNickLabel, 88, 28);
    lv_obj_set_width(s_dinoNickLabel, 264);
    lv_obj_set_style_text_font(s_dinoNickLabel, &lv_font_montserrat_14, 0);

    s_dinoMetaLabel = lv_label_create(s_dinoCard);
    lv_obj_set_pos(s_dinoMetaLabel, 88, 48);
    lv_obj_set_width(s_dinoMetaLabel, 264);
    lv_obj_set_style_text_font(s_dinoMetaLabel, &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_color(s_dinoMetaLabel, lv_color_hex(COL_TEXT_DIM), 0);

    s_dinoFactLabel = lv_label_create(s_dinoCard);
    lv_obj_set_pos(s_dinoFactLabel, 0, 90);
    lv_obj_set_width(s_dinoFactLabel, 350);
    lv_label_set_long_mode(s_dinoFactLabel, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_font(s_dinoFactLabel, &lv_font_montserrat_16, 0);
    lv_obj_set_style_text_color(s_dinoFactLabel, lv_color_hex(COL_TEXT_BRIGHT), 0);

    s_scanStatusLabel = lv_label_create(s_dinoCard);
    lv_obj_align(s_scanStatusLabel, LV_ALIGN_BOTTOM_LEFT, 0, -18);
    lv_obj_set_style_text_font(s_scanStatusLabel, &lv_font_montserrat_12, 0);

    s_scanBar = lv_bar_create(s_dinoCard);
    lv_obj_set_size(s_scanBar, 350, 10);
    lv_obj_align(s_scanBar, LV_ALIGN_BOTTOM_MID, 0, 0);
    lv_bar_set_range(s_scanBar, 0, 100);
    lv_obj_set_style_bg_color(s_scanBar, lv_color_hex(0x06151C), LV_PART_MAIN);
    lv_obj_set_style_radius(s_scanBar, 5, LV_PART_MAIN);
    lv_obj_set_style_radius(s_scanBar, 5, LV_PART_INDICATOR);

    // Bottom Action Buttons
    lv_obj_t *scanBtn = makeGizmoButton(parent, 184, 66, COL_PANEL_CARD, COL_GIZMO_CYAN,
                                        LV_SYMBOL_REFRESH " SCAN", &lv_font_montserrat_20, onScanClick);
    lv_obj_set_pos(scanBtn, 20, 306);

    s_roarBtn = makeGizmoButton(parent, 184, 66, 0x2E1115, COL_ALERT_CORAL,
                                LV_SYMBOL_AUDIO " ROAR!", &lv_font_montserrat_20, onRoarClick);
    lv_obj_set_pos(s_roarBtn, 206, 306);

    updateDinoCard();
}

void buildSettingsTab(lv_obj_t *parent) {
    lv_obj_t *list = lv_obj_create(parent);
    lv_obj_set_pos(list, 10, 8);
    lv_obj_set_size(list, 390, 366);
    lv_obj_set_style_bg_color(list, lv_color_hex(COL_BG_DEEP), 0);
    lv_obj_set_style_border_width(list, 0, 0);
    lv_obj_set_style_pad_all(list, 8, 0);
    lv_obj_set_style_pad_row(list, 12, 0);
    lv_obj_set_flex_flow(list, LV_FLEX_FLOW_COLUMN);

    // Brightness Card
    lv_obj_t *bCard = lv_obj_create(list);
    lv_obj_set_size(bCard, 368, 78);
    styleCard(bCard, COL_PANEL_CARD, COL_GIZMO_TEAL, 14);
    s_brightValLabel = lv_label_create(bCard);
    char bBuf[32];
    snprintf(bBuf, sizeof(bBuf), "Brightness: %u%%", static_cast<unsigned>((s_settings.brightness * 100) / 255));
    lv_label_set_text(s_brightValLabel, bBuf);
    lv_obj_set_style_text_font(s_brightValLabel, &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_color(s_brightValLabel, lv_color_hex(COL_TEXT_BRIGHT), 0);
    lv_obj_align(s_brightValLabel, LV_ALIGN_TOP_LEFT, 0, 0);

    lv_obj_t *bSlider = lv_slider_create(bCard);
    lv_obj_set_size(bSlider, 336, 16);
    lv_obj_align(bSlider, LV_ALIGN_BOTTOM_MID, 0, -4);
    lv_slider_set_range(bSlider, 35, 255);
    lv_slider_set_value(bSlider, s_settings.brightness, LV_ANIM_OFF);
    lv_obj_set_style_bg_color(bSlider, lv_color_hex(COL_GIZMO_CYAN), LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(bSlider, lv_color_hex(COL_GIZMO_CYAN), LV_PART_KNOB);
    lv_obj_add_event_cb(bSlider, onBrightnessChanged, LV_EVENT_VALUE_CHANGED, nullptr);

    // Volume Card
    lv_obj_t *vCard = lv_obj_create(list);
    lv_obj_set_size(vCard, 368, 78);
    styleCard(vCard, COL_PANEL_CARD, COL_GIZMO_TEAL, 14);
    s_volValLabel = lv_label_create(vCard);
    char vBuf[32];
    snprintf(vBuf, sizeof(vBuf), "Speaker Volume: %u%%", static_cast<unsigned>(s_settings.volume));
    lv_label_set_text(s_volValLabel, vBuf);
    lv_obj_set_style_text_font(s_volValLabel, &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_color(s_volValLabel, lv_color_hex(COL_TEXT_BRIGHT), 0);
    lv_obj_align(s_volValLabel, LV_ALIGN_TOP_LEFT, 0, 0);

    s_volSlider = lv_slider_create(vCard);
    lv_obj_set_size(s_volSlider, 336, 16);
    lv_obj_align(s_volSlider, LV_ALIGN_BOTTOM_MID, 0, -4);
    lv_slider_set_range(s_volSlider, 0, 100);
    lv_slider_set_value(s_volSlider, s_settings.volume, LV_ANIM_OFF);
    lv_obj_set_style_bg_color(s_volSlider, lv_color_hex(COL_AMBER_GOLD), LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(s_volSlider, lv_color_hex(COL_AMBER_GOLD), LV_PART_KNOB);
    lv_obj_add_event_cb(s_volSlider, onVolumeChanged, LV_EVENT_VALUE_CHANGED, nullptr);

    // Sleep Timeout Button
    static const char *kSleepLabels[4] = {"Auto-Sleep: 15 sec", "Auto-Sleep: 30 sec", "Auto-Sleep: 60 sec", "Auto-Sleep: Always On"};
    lv_obj_t *sleepBtn = makeGizmoButton(list, 368, 48, COL_PANEL_CARD, COL_GIZMO_TEAL,
                                         kSleepLabels[s_settings.sleepTimeoutIdx], &lv_font_montserrat_16, onSleepCycleClick);
    s_sleepBtnLabel = lv_obj_get_child(sleepBtn, 0);

    // Motion Toggles Card
    lv_obj_t *mCard = lv_obj_create(list);
    lv_obj_set_size(mCard, 368, 96);
    styleCard(mCard, COL_PANEL_CARD, COL_GIZMO_TEAL, 14);

    lv_obj_t *rwLbl = lv_label_create(mCard);
    lv_label_set_text(rwLbl, "Raise Wrist to Wake");
    lv_obj_set_style_text_font(rwLbl, &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_color(rwLbl, lv_color_hex(COL_TEXT_BRIGHT), 0);
    lv_obj_align(rwLbl, LV_ALIGN_TOP_LEFT, 0, 4);

    lv_obj_t *rwSw = lv_switch_create(mCard);
    lv_obj_align(rwSw, LV_ALIGN_TOP_RIGHT, 0, 0);
    if (s_settings.raiseToWake) lv_obj_add_state(rwSw, LV_STATE_CHECKED);
    lv_obj_add_event_cb(rwSw, onRaiseWakeChanged, LV_EVENT_VALUE_CHANGED, nullptr);

    lv_obj_t *srLbl = lv_label_create(mCard);
    lv_label_set_text(srLbl, "Shake Wrist for Roar");
    lv_obj_set_style_text_font(srLbl, &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_color(srLbl, lv_color_hex(COL_TEXT_BRIGHT), 0);
    lv_obj_align(srLbl, LV_ALIGN_BOTTOM_LEFT, 0, -4);

    lv_obj_t *srSw = lv_switch_create(mCard);
    lv_obj_align(srSw, LV_ALIGN_BOTTOM_RIGHT, 0, 0);
    if (s_settings.shakeToRoar) lv_obj_add_state(srSw, LV_STATE_CHECKED);
    lv_obj_add_event_cb(srSw, onShakeRoarChanged, LV_EVENT_VALUE_CHANGED, nullptr);

    // Clock Adjust Card
    lv_obj_t *cCard = lv_obj_create(list);
    lv_obj_set_size(cCard, 368, 96);
    styleCard(cCard, COL_PANEL_CARD, COL_GIZMO_TEAL, 14);

    s_clockSetLabel = lv_label_create(cCard);
    lv_label_set_text(s_clockSetLabel, "Set Clock: 12:00:00");
    lv_obj_set_style_text_font(s_clockSetLabel, &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_color(s_clockSetLabel, lv_color_hex(COL_GIZMO_CYAN), 0);
    lv_obj_align(s_clockSetLabel, LV_ALIGN_TOP_LEFT, 0, 0);

    static const char *kClkText[5] = {"-1H", "+1H", "-1M", "+1M", "00s"};
    for (int i = 0; i < 5; ++i) {
        lv_obj_t *cb = makeGizmoButton(cCard, 62, 40, COL_PANEL_DARK, COL_GIZMO_CYAN,
                                       kClkText[i], &lv_font_montserrat_14, onAdjustClockClick,
                                       reinterpret_cast<void *>(static_cast<uintptr_t>(i + 1)));
        lv_obj_set_pos(cb, i * 69, 32);
    }

    // Hardware Diagnostics Card
    lv_obj_t *hCard = lv_obj_create(list);
    lv_obj_set_size(hCard, 368, 94);
    styleCard(hCard, COL_PANEL_DARK, COL_GIZMO_TEAL, 14);
    s_hwInfoLabel = lv_label_create(hCard);
    lv_label_set_text(s_hwInfoLabel, "Checking Gizmo sensors...");
    lv_obj_set_style_text_font(s_hwInfoLabel, &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_color(s_hwInfoLabel, lv_color_hex(COL_TEXT_DIM), 0);
    lv_obj_align(s_hwInfoLabel, LV_ALIGN_TOP_LEFT, 0, -4);

    lv_obj_t *retrySdBtn = makeGizmoButton(hCard, 92, 28, COL_PANEL_CARD,
                                           COL_GIZMO_TEAL, "RETRY SD",
                                           &lv_font_montserrat_12, onRetrySdClick);
    lv_obj_align(retrySdBtn, LV_ALIGN_BOTTOM_RIGHT, -2, -2);

    lv_obj_t *powerOffBtn = makeGizmoButton(list, 368, 52, 0x2E1115, COL_ALERT_CORAL,
                                            "POWER OFF", &lv_font_montserrat_18, onPowerOffClick);
    s_powerOffBtnLabel = lv_obj_get_child(powerOffBtn, 0);
}

} // namespace

void gizmoUiStartSdLoad() {
    startSdLoaderTasks();
}

void gizmoUiInit(const GizmoSettings &initialSettings, const GizmoCallbacks &callbacks) {
    s_settings = initialSettings;
    s_cb = callbacks;
    if (!g_sdCardMounted) {
        snprintf(s_sdStatusText, sizeof(s_sdStatusText),
                 "SD Card: none (built-in data)");
    }

    s_root = lv_screen_active();
    lv_obj_set_style_bg_color(s_root, lv_color_hex(COL_BG_DEEP), 0);
    lv_obj_set_style_bg_opa(s_root, LV_OPA_COVER, 0);
    lv_obj_remove_flag(s_root, LV_OBJ_FLAG_SCROLLABLE);

    buildTopBar();
    buildDock();

    for (uint8_t i = 0; i < 4; ++i) {
        lv_obj_t *cont = lv_obj_create(s_root);
        lv_obj_set_pos(cont, 0, 44);
        lv_obj_set_size(cont, GIZMO_SCREEN_W, 382);
        lv_obj_set_style_bg_opa(cont, LV_OPA_TRANSP, 0);
        lv_obj_set_style_border_width(cont, 0, 0);
        lv_obj_set_style_pad_all(cont, 0, 0);
        lv_obj_remove_flag(cont, LV_OBJ_FLAG_SCROLLABLE);
        s_tabContainers[i] = cont;
    }

    buildWatchTab(s_tabContainers[0]);
    buildShrinkTab(s_tabContainers[1]);
    buildScannerTab(s_tabContainers[2]);
    buildSettingsTab(s_tabContainers[3]);

    gizmoUiSwitchTab(GizmoTab::WATCH);
}

void gizmoUiSwitchTab(GizmoTab tab) {
    s_activeTab = tab;
    uint8_t active = static_cast<uint8_t>(tab);
    for (uint8_t i = 0; i < 4; ++i) {
        if (i == active) {
            lv_obj_remove_flag(s_tabContainers[i], LV_OBJ_FLAG_HIDDEN);
            lv_obj_set_style_bg_color(s_dockBtns[i], lv_color_hex(0x0E3545), 0);
            lv_obj_set_style_border_color(s_dockBtns[i], lv_color_hex(COL_GIZMO_CYAN), 0);
        } else {
            lv_obj_add_flag(s_tabContainers[i], LV_OBJ_FLAG_HIDDEN);
            lv_obj_set_style_bg_color(s_dockBtns[i], lv_color_hex(COL_PANEL_DARK), 0);
            lv_obj_set_style_border_color(s_dockBtns[i], lv_color_hex(0x133342), 0);
        }
    }
    if (s_topTime) {
        if (tab == GizmoTab::WATCH) {
            lv_obj_add_flag(s_topTime, LV_OBJ_FLAG_HIDDEN);
        } else {
            lv_obj_remove_flag(s_topTime, LV_OBJ_FLAG_HIDDEN);
        }
    }
}

GizmoTab gizmoUiGetActiveTab() {
    return s_activeTab;
}

void gizmoUiHandleShake(const GizmoTelemetry &telemetry, const GizmoSettings &settings) {
    (void)telemetry;
    if (!settings.shakeToRoar) return;

    if (s_activeTab == GizmoTab::SHRINK) {
        triggerShrink(!s_isShrunk);
    } else if (s_activeTab == GizmoTab::SCANNER) {
        triggerCurrentDinoRoar();
    } else {
        s_randomRoarIdx = (s_randomRoarIdx + 1) % dinoCount();
        const DinoEntry &d = dinoAt(s_randomRoarIdx);
        if (s_quickRoarLabel) lv_label_set_text(s_quickRoarLabel, d.name);
        gizmoAudioPlay(d.roarSound);
        if (s_cb.onTriggerScreenPulse) s_cb.onTriggerScreenPulse(d.accentHex);
    }
}

void gizmoUiUpdate(const GizmoTelemetry &t, const GizmoSettings &settings) {
    (void)settings;
    s_lastTelemetry = t;
    if (s_sdUiRefreshPending) {
        s_sdUiRefreshPending = false;
        updateDinoCard();
    }

    static const char *kDays[7] = {"SUN", "MON", "TUE", "WED", "THU", "FRI", "SAT"};
    static const char *kMons[13] = {"", "JAN", "FEB", "MAR", "APR", "MAY", "JUN",
                                    "JUL", "AUG", "SEP", "OCT", "NOV", "DEC"};

    char hmBuf[12];
    snprintf(hmBuf, sizeof(hmBuf), "%02u:%02u", t.hour, t.minute);
    lv_label_set_text(s_topTime, hmBuf);
    lv_label_set_text(s_watchTimeLabel, hmBuf);

    char secBuf[8];
    snprintf(secBuf, sizeof(secBuf), ":%02u", t.second);
    lv_label_set_text(s_watchSecLabel, secBuf);
    lv_arc_set_value(s_watchArc, t.second % 60);

    uint8_t wd = t.weekday < 7 ? t.weekday : 0;
    uint8_t mo = (t.month >= 1 && t.month <= 12) ? t.month : 1;
    char dateBuf[24];
    snprintf(dateBuf, sizeof(dateBuf), "%s %02u %s", kDays[wd], t.day, kMons[mo]);
    lv_label_set_text(s_watchDateLabel, dateBuf);

    // Battery
    char batBuf[16];
    if (t.pmuReady) {
        snprintf(batBuf, sizeof(batBuf), "%s%d%%", t.isCharging ? LV_SYMBOL_CHARGE " " : "", t.batteryPercent);
        lv_obj_set_style_text_color(
            s_battLabel,
            lv_color_hex(t.isCharging ? COL_AMBER_GOLD : (t.batteryPercent <= 20 ? COL_ALERT_CORAL : COL_DINO_GREEN)),
            0);
    } else {
        snprintf(batBuf, sizeof(batBuf), "USB");
    }
    lv_label_set_text(s_battLabel, batBuf);

    // Steps & motion bar
    char stBuf[24];
    snprintf(stBuf, sizeof(stBuf), "%lu steps", static_cast<unsigned long>(t.stepCount));
    lv_label_set_text(s_stepsLabel, stBuf);

    float deltaG = fabsf(t.accelMag - 1.0f);
    int32_t barVal = static_cast<int32_t>(deltaG * 140.0f);
    if (barVal < 8) barVal = 8;
    if (barVal > 100) barVal = 100;
    lv_bar_set_value(s_motionBar, barVal, LV_ANIM_ON);

    // Settings tab live fields
    if (s_clockSetLabel) {
        char csBuf[32];
        snprintf(csBuf, sizeof(csBuf), "Set Clock: %02u:%02u:%02u", t.hour, t.minute, t.second);
        lv_label_set_text(s_clockSetLabel, csBuf);
    }
    if (s_hwInfoLabel) {
        char hwBuf[160];
        snprintf(hwBuf, sizeof(hwBuf),
                 "Batt: %dmV (%d%%) | IMU: %s (%.2fg)\n"
                 "RTC: %s | %s\n"
                 "SD Audio: Put 16kHz WAVs in /dino/ & /sfx/",
                 t.batteryMv, t.batteryPercent,
                 t.imuReady ? "OK" : "ERR", t.accelMag,
                 t.rtcReady ? "OK" : "ERR",
                 s_sdStatusText[0] ? s_sdStatusText :
                 (t.sdReady ? "SD Card: mounted" : "SD Card: none"));
        lv_label_set_text(s_hwInfoLabel, hwBuf);
    }
}

const GizmoSettings &gizmoUiGetSettings() {
    return s_settings;
}
