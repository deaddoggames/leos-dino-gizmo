#pragma once

#include <Arduino.h>

// Audio hardware pins (Waveshare ESP32-S3-Touch-AMOLED-2.06)
#define AUDIO_I2S_BCLK 41
#define AUDIO_I2S_LRCK 45
#define AUDIO_I2S_DOUT 40
#define AUDIO_I2S_DIN  42
#define AUDIO_I2S_MCLK 16
#define AUDIO_PA_EN    46

#define AUDIO_SAMPLE_RATE 16000

// Screen dimensions
#define GIZMO_SCREEN_W 410
#define GIZMO_SCREEN_H 502

// Leo's Dinosaur Adventures Gizmo Palette (hex for lv_color_hex)
#define COL_BG_DEEP        0x050E14
#define COL_PANEL_DARK     0x0B1E29
#define COL_PANEL_CARD     0x102A38
#define COL_GIZMO_CYAN     0x00E5FF
#define COL_GIZMO_TEAL     0x0097A7
#define COL_AMBER_GOLD     0xFFB300
#define COL_DINO_GREEN     0x2EE56B
#define COL_ALERT_CORAL    0xFF5252
#define COL_TEXT_BRIGHT    0xF2FBFF
#define COL_TEXT_DIM       0x7FA8BA

enum class GizmoTab : uint8_t {
    WATCH = 0,
    SHRINK = 1,
    SCANNER = 2,
    SETTINGS = 3
};

struct GizmoTelemetry {
    uint8_t hour;
    uint8_t minute;
    uint8_t second;
    uint8_t day;
    uint8_t month;
    uint16_t year;
    uint8_t weekday; // 0=Sun..6=Sat

    int batteryPercent;
    int batteryMv;
    bool isCharging;
    bool isUsbConnected;
    bool pmuReady;
    bool rtcReady;
    bool imuReady;
    bool sdReady;

    float accelX;
    float accelY;
    float accelZ;
    float accelMag;
    uint32_t stepCount;
};

struct GizmoSettings {
    uint8_t brightness;      // 30..255
    uint8_t volume;          // 0..100
    bool muted;
    uint8_t sleepTimeoutIdx; // 0=15s, 1=30s, 2=60s, 3=Always On
    bool raiseToWake;
    bool shakeToRoar;
};
