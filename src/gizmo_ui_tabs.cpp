#include "gizmo_ui_internal.h"
#include "gizmo_png_decode.h"

namespace gizmo_ui_internal {

void styleCard(lv_obj_t *obj, uint32_t bgHex, uint32_t borderHex, int32_t radius) {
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
            void *decodedDrawBuf = nullptr;
            uint32_t rawWidth = 0;
            uint32_t rawHeight = 0;
            uint32_t rawError = gizmoPngDecodeDrawBuf(
                s_dinoPngData, imageSize,
                &decodedDrawBuf, &rawWidth, &rawHeight);
            if (rawError == 0 && decodedDrawBuf) {
                if (s_dinoPngDrawBuf) lv_draw_buf_destroy(s_dinoPngDrawBuf);
                s_dinoPngDrawBuf =
                    reinterpret_cast<lv_draw_buf_t *>(decodedDrawBuf);
                decodedDrawBuf = nullptr;
                size_t pixelCount = static_cast<size_t>(rawWidth) *
                                    static_cast<size_t>(rawHeight);
                lv_color32_t *pixels =
                    reinterpret_cast<lv_color32_t *>(s_dinoPngDrawBuf->data);
                for (size_t i = 0; i < pixelCount; ++i) {
                    uint8_t red = pixels[i].red;
                    pixels[i].red = pixels[i].blue;
                    pixels[i].blue = red;
                }
                lv_image_set_src(s_dinoImage, s_dinoPngDrawBuf);
                lv_obj_remove_flag(s_dinoImage, LV_OBJ_FLAG_HIDDEN);
                lv_obj_add_flag(s_dinoMonogram, LV_OBJ_FLAG_HIDDEN);
            } else {
                Serial.printf("PNG decode failed: error=%u\n", rawError);
                lv_obj_add_flag(s_dinoImage, LV_OBJ_FLAG_HIDDEN);
                lv_obj_remove_flag(s_dinoMonogram, LV_OBJ_FLAG_HIDDEN);
            }
            if (decodedDrawBuf) gizmoPngFreeDrawBuf(decodedDrawBuf);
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



lv_obj_t *makeGizmoButton(lv_obj_t *parent, int32_t w, int32_t h, uint32_t bgHex, uint32_t borderHex,
                          const char *text, const lv_font_t *font, lv_event_cb_t cb, void *userData) {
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

void buildScanGifOverlay() {
    s_scanGifOverlay = lv_obj_create(s_root);
    lv_obj_set_pos(s_scanGifOverlay, 0, 0);
    lv_obj_set_size(s_scanGifOverlay, GIZMO_SCREEN_W, GIZMO_SCREEN_H);
    lv_obj_set_style_bg_color(s_scanGifOverlay, lv_color_hex(COL_BG_DEEP), 0);
    lv_obj_set_style_bg_opa(s_scanGifOverlay, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(s_scanGifOverlay, 0, 0);
    lv_obj_set_style_pad_all(s_scanGifOverlay, 0, 0);
    lv_obj_set_style_radius(s_scanGifOverlay, 0, 0);
    lv_obj_remove_flag(s_scanGifOverlay, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_event_cb(s_scanGifOverlay, onScanGifOverlayClick,
                        LV_EVENT_CLICKED, nullptr);

    s_scanGif = lv_gif_create(s_scanGifOverlay);
    lv_obj_set_size(s_scanGif, GIZMO_SCREEN_W, GIZMO_SCREEN_H);
    lv_obj_center(s_scanGif);
    lv_image_set_inner_align(s_scanGif, LV_IMAGE_ALIGN_STRETCH);
    lv_obj_add_event_cb(s_scanGif, onScanGifReady, LV_EVENT_READY, nullptr);

    lv_obj_add_flag(s_scanGifOverlay, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_foreground(s_scanGifOverlay);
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

} // namespace gizmo_ui_internal
