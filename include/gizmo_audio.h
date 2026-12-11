#pragma once

#include <Arduino.h>
#include "dino_data.h"

// Initialize ES8311 codec, I2S bus, and background playback task.
bool gizmoAudioInit();

// Queue a sound effect or dinosaur roar (non-blocking).
// If an SD card is mounted and contains /sfx/<name>.wav or /dino/<id>.wav,
// plays the WAV; otherwise synthesizes the sound procedurally.
void gizmoAudioPlay(SoundId id);

// Set speaker volume (0..100) and mute state.
void gizmoAudioSetVolume(uint8_t volume, bool muted);

// Returns true while audio is actively playing.
bool gizmoAudioIsPlaying();
