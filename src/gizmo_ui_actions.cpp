#include "gizmo_ui_internal.h"

namespace gizmo_ui_internal {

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
    gizmoAudioPlay(SoundId::RADAR_PING);
    if (playDinoScanGif()) return;

    lv_label_set_text(s_scanStatusLabel, "SCANNING ERA SIGNATURES...");
    lv_obj_set_style_text_color(s_scanStatusLabel, lv_color_hex(COL_GIZMO_CYAN), 0);

    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, s_scanBar);
    lv_anim_set_exec_cb(&a, animScanBarCb);
    lv_anim_set_values(&a, 5, 100);
    lv_anim_set_duration(&a, 650);
    lv_anim_set_path_cb(&a, lv_anim_path_ease_out);
    lv_anim_start(&a);
}

bool playDinoScanGif() {
    if (!g_sdCardMounted || !s_sdLoaderFinished || !s_scanGifOverlay || !s_scanGif) {
        return false;
    }

    const DinoEntry &d = dinoAt(s_dinoIdx);
    char gifPath[64];
    snprintf(gifPath, sizeof(gifPath), "/dino/%s.gif", d.id);

    size_t gifSize = 0;
    char gifStatus[96] = {};
    uint8_t *gifData = readSdFileBounded(
        gifPath, 4 * 1024 * 1024, 2500,
        &gifSize, gifStatus, sizeof(gifStatus));
    if (!gifData) return false;

    uint8_t *oldGifData = s_dinoGifData;
    s_dinoGifData = gifData;

    lv_image_dsc_t gifDsc = {};
    gifDsc.header.magic = LV_IMAGE_HEADER_MAGIC;
    gifDsc.data_size = gifSize;
    gifDsc.data = gifData;

    lv_gif_set_src(s_scanGif, &gifDsc);
    if (!lv_gif_is_loaded(s_scanGif)) {
        heap_caps_free(gifData);
        s_dinoGifData = nullptr;
        if (oldGifData) heap_caps_free(oldGifData);
        return false;
    }

    lv_gif_restart(s_scanGif);
    lv_gif_set_loop_count(s_scanGif, 1);
    lv_obj_remove_flag(s_scanGifOverlay, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_foreground(s_scanGifOverlay);
    if (oldGifData) heap_caps_free(oldGifData);
    return true;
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

void onScanGifReady(lv_event_t *e) {
    (void)e;
    lv_obj_add_flag(s_scanGifOverlay, LV_OBJ_FLAG_HIDDEN);
}

void onScanGifOverlayClick(lv_event_t *e) {
    (void)e;
    lv_gif_pause(s_scanGif);
    lv_obj_add_flag(s_scanGifOverlay, LV_OBJ_FLAG_HIDDEN);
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

} // namespace gizmo_ui_internal
