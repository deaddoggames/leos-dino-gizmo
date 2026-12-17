#pragma once

#include "gizmo_ui.h"
#include "gizmo_audio.h"
#include "gizmo_sd.h"

#include <SD_MMC.h>
#include <vector>
#include <esp_heap_caps.h>

extern volatile bool g_sdCardMounted;

namespace gizmo_ui_internal {

extern GizmoSettings s_settings;
extern GizmoCallbacks s_cb;
extern GizmoTelemetry s_lastTelemetry;
extern GizmoTab s_activeTab;

extern lv_obj_t *s_root;
extern lv_obj_t *s_topBadge;
extern lv_obj_t *s_topTime;
extern lv_obj_t *s_muteBtn;
extern lv_obj_t *s_muteIcon;
extern lv_obj_t *s_battLabel;

extern lv_obj_t *s_tabContainers[4];
extern lv_obj_t *s_dockBtns[4];

extern lv_obj_t *s_watchArc;
extern lv_obj_t *s_watchTimeLabel;
extern lv_obj_t *s_watchSecLabel;
extern lv_obj_t *s_watchDateLabel;
extern lv_obj_t *s_watchSizePill;
extern lv_obj_t *s_watchSizeLabel;
extern lv_obj_t *s_stepsLabel;
extern lv_obj_t *s_motionBar;
extern lv_obj_t *s_quickRoarLabel;

extern lv_obj_t *s_shrinkRingOuter;
extern lv_obj_t *s_shrinkRingInner;
extern lv_obj_t *s_shrinkCore;
extern lv_obj_t *s_shrinkCoreText;
extern lv_obj_t *s_shrinkStateLabel;
extern lv_obj_t *s_shrinkScaleLabel;
extern bool s_isShrunk;
extern int32_t s_currentScalePct;

extern size_t s_dinoIdx;
extern lv_obj_t *s_dinoIndexLabel;
extern lv_obj_t *s_dinoCard;
extern lv_obj_t *s_dinoCrest;
extern lv_obj_t *s_dinoMonogram;
extern lv_obj_t *s_dinoImage;
extern lv_obj_t *s_dinoNameLabel;
extern lv_obj_t *s_dinoNickLabel;
extern lv_obj_t *s_dinoMetaLabel;
extern lv_obj_t *s_dinoFactLabel;
extern lv_obj_t *s_scanBar;
extern lv_obj_t *s_scanStatusLabel;
extern lv_obj_t *s_roarBtn;
extern lv_obj_t *s_scanGifOverlay;
extern lv_obj_t *s_scanGif;

extern lv_obj_t *s_brightValLabel;
extern lv_obj_t *s_volValLabel;
extern lv_obj_t *s_sleepBtnLabel;
extern lv_obj_t *s_powerOffBtnLabel;
extern lv_obj_t *s_clockSetLabel;
extern lv_obj_t *s_hwInfoLabel;
extern lv_obj_t *s_volSlider;

extern uint32_t s_randomRoarIdx;
extern bool s_powerOffConfirmed;

extern std::vector<DinoEntry> s_dinosaurs;
extern std::vector<char *> s_dinoOwnedStrings;
extern uint8_t *s_dinoPngData;
extern lv_draw_buf_t *s_dinoPngDrawBuf;
extern uint8_t *s_dinoGifData;
extern char s_sdStatusText[96];
extern volatile bool s_sdLoaderFinished;
extern volatile bool s_sdUiRefreshPending;
extern TaskHandle_t s_sdLoaderTask;

void startSdLoaderTasks();
size_t dinoCount();
const DinoEntry &dinoAt(size_t index);
uint8_t *readSdFileBounded(const char *path, size_t maxSize, uint32_t timeoutMs,
                           size_t *outSize, char *statusText, size_t statusTextSize);

void updateDinoCard();
void refreshMuteButton();
void updateSizeBadges();
void triggerShrink(bool shrink);
void triggerDinoScan();
void triggerCurrentDinoRoar();
bool playDinoScanGif();

void onDockBtnClick(lv_event_t *e);
void onMuteClick(lv_event_t *e);
void onQuickRoarClick(lv_event_t *e);
void onWatchCoreClick(lv_event_t *e);
void onShrinkClick(lv_event_t *e);
void onGrowClick(lv_event_t *e);
void onPrevDinoClick(lv_event_t *e);
void onNextDinoClick(lv_event_t *e);
void onScanClick(lv_event_t *e);
void onRoarClick(lv_event_t *e);
void onScanGifReady(lv_event_t *e);
void onScanGifOverlayClick(lv_event_t *e);
void onBrightnessChanged(lv_event_t *e);
void onVolumeChanged(lv_event_t *e);
void onSleepCycleClick(lv_event_t *e);
void onRetrySdClick(lv_event_t *e);
void onPowerOffClick(lv_event_t *e);
void onRaiseWakeChanged(lv_event_t *e);
void onShakeRoarChanged(lv_event_t *e);
void onAdjustClockClick(lv_event_t *e);

void styleCard(lv_obj_t *obj, uint32_t bgHex, uint32_t borderHex, int32_t radius = 18);
lv_obj_t *makeGizmoButton(lv_obj_t *parent, int32_t w, int32_t h,
                          uint32_t bgHex, uint32_t borderHex,
                          const char *text, const lv_font_t *font,
                          lv_event_cb_t cb, void *userData = nullptr);

void buildTopBar();
void buildDock();
void buildWatchTab(lv_obj_t *parent);
void buildShrinkTab(lv_obj_t *parent);
void buildScannerTab(lv_obj_t *parent);
void buildSettingsTab(lv_obj_t *parent);
void buildScanGifOverlay();

} // namespace gizmo_ui_internal
