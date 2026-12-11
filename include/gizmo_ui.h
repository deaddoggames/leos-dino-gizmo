#pragma once

#include <Arduino.h>
#include <lvgl.h>
#include "gizmo_config.h"
#include "dino_data.h"

struct GizmoCallbacks {
    void (*onSetBrightness)(uint8_t brightness);
    void (*onSetVolume)(uint8_t volume, bool muted);
    void (*onAdjustRtc)(int8_t deltaHours, int8_t deltaMinutes, bool zeroSeconds);
    void (*onTriggerScreenPulse)(uint32_t colorHex);
    void (*onPowerOff)(void);
};

void gizmoUiInit(const GizmoSettings &initialSettings, const GizmoCallbacks &callbacks);
void gizmoUiUpdate(const GizmoTelemetry &telemetry, const GizmoSettings &settings);
void gizmoUiStartSdLoad();

void gizmoUiSwitchTab(GizmoTab tab);
GizmoTab gizmoUiGetActiveTab();

// Triggered by wrist shake or hardware action
void gizmoUiHandleShake(const GizmoTelemetry &telemetry, const GizmoSettings &settings);

// Accessor for current settings modified by UI
const GizmoSettings &gizmoUiGetSettings();
