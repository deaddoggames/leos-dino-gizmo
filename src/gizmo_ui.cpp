#include "gizmo_ui_internal.h"

namespace gizmo_ui_internal {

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
lv_obj_t *s_scanGifOverlay = nullptr;
lv_obj_t *s_scanGif = nullptr;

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

std::vector<DinoEntry> s_dinosaurs;
std::vector<char *> s_dinoOwnedStrings;
uint8_t *s_dinoPngData = nullptr;
lv_draw_buf_t *s_dinoPngDrawBuf = nullptr;
uint8_t *s_dinoGifData = nullptr;
char s_sdStatusText[96] = "SD Card: checking...";
volatile bool s_sdLoaderFinished = false;
volatile bool s_sdUiRefreshPending = false;
TaskHandle_t s_sdLoaderTask = nullptr;

} // namespace gizmo_ui_internal

using namespace gizmo_ui_internal;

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
    buildScanGifOverlay();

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
