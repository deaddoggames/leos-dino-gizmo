#include <Arduino.h>
#include <Wire.h>
#include <FS.h>
#include <SD_MMC.h>
#include <lvgl.h>
#include <math.h>
#include <string.h>

#include "pin_config.h"
#include "Arduino_GFX_Library.h"
#include "Arduino_DriveBus_Library.h"
#include "SensorPCF85063.hpp"
#include "SensorQMI8658.hpp"
#include "XPowersLib.h"

#include "gizmo_config.h"
#include "gizmo_audio.h"
#include "gizmo_ui.h"
#include "gizmo_sd.h"

volatile bool g_sdCardMounted = false;

namespace {

Arduino_DataBus *s_bus = new Arduino_ESP32QSPI(
    LCD_CS, LCD_SCLK, LCD_SDIO0, LCD_SDIO1, LCD_SDIO2, LCD_SDIO3);

Arduino_CO5300 *s_gfx = new Arduino_CO5300(
    s_bus, LCD_RESET, 0 /* rotation */, LCD_WIDTH, LCD_HEIGHT,
    22 /* col_offset1 */, 0, 0, 0);

std::shared_ptr<Arduino_IIC_DriveBus> s_iicBus =
    std::make_shared<Arduino_HWIIC>(IIC_SDA, IIC_SCL, &Wire);

void touchIntHandler();
std::unique_ptr<Arduino_IIC> s_touch(
    new Arduino_FT3x68(s_iicBus, FT3168_DEVICE_ADDRESS, TP_RESET, TP_INT, touchIntHandler));

XPowersPMU s_power;
SensorPCF85063 s_rtc;
SensorQMI8658 s_qmi;

lv_display_t *s_disp = nullptr;
lv_color_t *s_drawBuf = nullptr;

GizmoTelemetry s_telemetry = {};
bool s_touchReady = false;
GizmoSettings s_settings = {
    .brightness = 210,
    .volume = 82,
    .muted = false,
    .sleepTimeoutIdx = 1, // 30s
    .raiseToWake = true,
    .shakeToRoar = true
};

bool s_touchActive = false;
bool s_displayAsleep = false;
uint32_t s_lastActivityMs = 0;
uint32_t s_lastUiUpdateMs = 0;
uint32_t s_lastImuReadMs = 0;
uint32_t s_lastShakeMs = 0;
uint32_t s_lastStepMs = 0;
uint32_t s_pulseRestoreMs = 0;
uint32_t s_lastPwrKeyMs = 0;
uint32_t s_pwrWakeGuardUntil = 0;
uint32_t s_wakeGraceUntil = 0;
bool s_pulseActive = false;
bool s_stepArmed = true;

void touchIntHandler() {
    s_touch->IIC_Interrupt_Flag = true;
}

uint32_t lvTickCb() {
    return millis();
}

void wakeDisplay() {
    uint32_t now = millis();
    s_lastActivityMs = now;
    s_pwrWakeGuardUntil = now + 1500;
    s_wakeGraceUntil = now + 5000;
    if (s_displayAsleep) {
        s_displayAsleep = false;
        s_gfx->displayOn();
        s_gfx->setBrightness(s_settings.brightness);
    }
}

void sleepDisplay() {
    if (!s_displayAsleep) {
        s_displayAsleep = true;
        s_gfx->displayOff();
    }
}

void dispFlushCb(lv_display_t *disp, const lv_area_t *area, uint8_t *pxMap) {
    uint32_t w = lv_area_get_width(area);
    uint32_t h = lv_area_get_height(area);
    s_gfx->draw16bitRGBBitmap(area->x1, area->y1, reinterpret_cast<uint16_t *>(pxMap), w, h);
    lv_display_flush_ready(disp);
}

void rounderEventCb(lv_event_t *e) {
    lv_area_t *area = static_cast<lv_area_t *>(lv_event_get_param(e));
    area->x1 = (area->x1 >> 1) << 1;
    area->y1 = (area->y1 >> 1) << 1;
    area->x2 = ((area->x2 >> 1) << 1) + 1;
    area->y2 = ((area->y2 >> 1) << 1) + 1;
}

void touchpadReadCb(lv_indev_t *indev, lv_indev_data_t *data) {
    (void)indev;
    if (!s_touchReady) {
        data->state = LV_INDEV_STATE_REL;
        return;
    }
    if (s_touch->IIC_Interrupt_Flag || s_touchActive) {
        int32_t fingers = static_cast<int32_t>(
            s_touch->IIC_Read_Device_Value(s_touch->Arduino_IIC_Touch::Value_Information::TOUCH_FINGER_NUMBER));
        if (fingers > 0) {
            int32_t x = static_cast<int32_t>(
                s_touch->IIC_Read_Device_Value(s_touch->Arduino_IIC_Touch::Value_Information::TOUCH_COORDINATE_X));
            int32_t y = static_cast<int32_t>(
                s_touch->IIC_Read_Device_Value(s_touch->Arduino_IIC_Touch::Value_Information::TOUCH_COORDINATE_Y));

            if (s_displayAsleep) {
                // Consume the wake-up tap so it doesn't click a random button underneath
                wakeDisplay();
                s_touch->IIC_Interrupt_Flag = false;
                s_touchActive = false;
                data->state = LV_INDEV_STATE_REL;
                return;
            }

            if (x >= 0 && y >= 0 && x < LCD_WIDTH && y < LCD_HEIGHT) {
                s_touchActive = true;
                s_lastActivityMs = millis();
                data->state = LV_INDEV_STATE_PR;
                data->point.x = x;
                data->point.y = y;
                return;
            }
        }
        s_touch->IIC_Interrupt_Flag = false;
        s_touchActive = false;
    }
    data->state = LV_INDEV_STATE_REL;
}

uint8_t calcWeekday(uint16_t y, uint8_t m, uint8_t d) {
    static const int t[] = {0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4};
    if (m < 3) y -= 1;
    return static_cast<uint8_t>((y + y / 4 - y / 100 + y / 400 + t[m - 1] + d) % 7);
}

void seedCompileTimeRtc() {
    const char *dStr = __DATE__; // e.g. "Dec  6 2026"
    const char *tStr = __TIME__; // e.g. "21:45:00"
    static const char *kMons[12] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                    "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
    uint8_t mon = 1;
    for (uint8_t i = 0; i < 12; ++i) {
        if (strncmp(dStr, kMons[i], 3) == 0) {
            mon = i + 1;
            break;
        }
    }
    uint8_t day = static_cast<uint8_t>(atoi(dStr + 4));
    uint16_t year = static_cast<uint16_t>(atoi(dStr + 7));
    uint8_t hr = static_cast<uint8_t>(atoi(tStr));
    uint8_t mn = static_cast<uint8_t>(atoi(tStr + 3));
    uint8_t sc = static_cast<uint8_t>(atoi(tStr + 6));
    s_rtc.setDateTime(year, mon, day, hr, mn, sc);
}

void cbSetBrightness(uint8_t brightness) {
    s_settings.brightness = brightness;
    if (!s_displayAsleep) {
        s_gfx->setBrightness(brightness);
    }
}

void cbSetVolume(uint8_t volume, bool muted) {
    s_settings.volume = volume;
    s_settings.muted = muted;
    gizmoAudioSetVolume(volume, muted);
}

void cbAdjustRtc(int8_t deltaHours, int8_t deltaMinutes, bool zeroSeconds) {
    if (!s_telemetry.rtcReady) return;
    RTC_DateTime dt = s_rtc.getDateTime();
    int hr = static_cast<int>(dt.getHour()) + deltaHours;
    int mn = static_cast<int>(dt.getMinute()) + deltaMinutes;
    int sc = zeroSeconds ? 0 : static_cast<int>(dt.getSecond());
    while (mn < 0) { mn += 60; hr -= 1; }
    while (mn >= 60) { mn -= 60; hr += 1; }
    while (hr < 0) hr += 24;
    while (hr >= 24) hr -= 24;
    s_rtc.setDateTime(dt.getYear(), dt.getMonth(), dt.getDay(),
                      static_cast<uint8_t>(hr), static_cast<uint8_t>(mn), static_cast<uint8_t>(sc));
    s_telemetry.hour = static_cast<uint8_t>(hr);
    s_telemetry.minute = static_cast<uint8_t>(mn);
    s_telemetry.second = static_cast<uint8_t>(sc);
    gizmoUiUpdate(s_telemetry, s_settings);
}

void cbTriggerScreenPulse(uint32_t colorHex) {
    (void)colorHex;
    wakeDisplay();
    s_gfx->setBrightness(255);
    s_pulseActive = true;
    s_pulseRestoreMs = millis() + 200;
}

void cbPowerOff() {
    Serial.println("Powering off...");
    s_gfx->displayOff();
    s_gfx->setBrightness(0);
    if (s_telemetry.pmuReady) {
        s_power.enableWakeup();
        s_power.wakeupControl(XPOWERS_AXP2101_WAKEUP_PWROK_TO_LOW, true);
        s_power.wakeupControl(XPOWERS_AXP2101_WAKEUP_IRQ_PIN_TO_LOW, true);
        s_power.shutdown();
    }
    delay(100);
}

uint32_t getSleepTimeoutMs(uint8_t idx) {
    switch (idx) {
        case 0: return 15000;
        case 1: return 30000;
        case 2: return 60000;
        default: return 0; // Always on
    }
}

void pollSensorsAndTelemetry() {
    uint32_t now = millis();

    // IMU @ ~40Hz
    if (s_telemetry.imuReady && (now - s_lastImuReadMs >= 25)) {
        s_lastImuReadMs = now;
        IMUdata acc;
        if (s_qmi.getDataReady() && s_qmi.getAccelerometer(acc.x, acc.y, acc.z)) {
            float mag = sqrtf(acc.x * acc.x + acc.y * acc.y + acc.z * acc.z);
            s_telemetry.accelX = acc.x;
            s_telemetry.accelY = acc.y;
            s_telemetry.accelZ = acc.z;
            s_telemetry.accelMag = mag;

            // Step detector
            if (s_stepArmed && mag > 1.24f && (now - s_lastStepMs > 280)) {
                s_telemetry.stepCount++;
                s_stepArmed = false;
                s_lastStepMs = now;
            } else if (!s_stepArmed && mag < 1.08f) {
                s_stepArmed = true;
            }

            // Raise-to-wake when screen is sleeping
            if (s_displayAsleep && s_settings.raiseToWake) {
                if (fabsf(mag - 1.0f) > 0.35f || (acc.y < -0.55f && acc.z > 0.35f)) {
                    wakeDisplay();
                }
            }

            // Shake-to-roar / shake-to-shrink
            if (!s_displayAsleep && mag > 2.15f && (now - s_lastShakeMs > 1500)) {
                s_lastShakeMs = now;
                s_lastActivityMs = now;
                gizmoUiHandleShake(s_telemetry, gizmoUiGetSettings());
            }
        }
    }

    // PMU PWR key polling (AXP2101 IRQ) - safe I2C polling instead of GPIO 35
    if (s_telemetry.pmuReady) {
        s_power.getIrqStatus();
        if (s_power.isPekeyShortPressIrq()) {
            s_power.clearIrqStatus();
            if (now >= s_pwrWakeGuardUntil && now - s_lastPwrKeyMs >= 1500) {
                s_lastPwrKeyMs = now;
                s_pwrWakeGuardUntil = now + 1500;
                if (s_displayAsleep) {
                    wakeDisplay();
                }
            }
        }
        if (s_power.isPekeyLongPressIrq()) {
            s_power.clearIrqStatus();
        }
    }

    // Periodic RTC + Battery + UI refresh (~250ms)
    if (now - s_lastUiUpdateMs >= 250) {
        s_lastUiUpdateMs = now;

        if (s_telemetry.rtcReady) {
            RTC_DateTime dt = s_rtc.getDateTime();
            s_telemetry.year = dt.getYear();
            s_telemetry.month = dt.getMonth();
            s_telemetry.day = dt.getDay();
            s_telemetry.hour = dt.getHour();
            s_telemetry.minute = dt.getMinute();
            s_telemetry.second = dt.getSecond();
            s_telemetry.weekday = calcWeekday(s_telemetry.year, s_telemetry.month, s_telemetry.day);
        }

        if (s_telemetry.pmuReady) {
            s_telemetry.isCharging = s_power.isCharging();
            s_telemetry.isUsbConnected = s_power.isVbusIn();
            s_telemetry.batteryMv = s_power.getBattVoltage();
            s_telemetry.batteryPercent = s_power.isBatteryConnect() ? s_power.getBatteryPercent() : 100;
        }

        if (!s_displayAsleep) {
            gizmoUiUpdate(s_telemetry, gizmoUiGetSettings());
        }
    }

    // Restore brightness after pulse
    if (s_pulseActive && now >= s_pulseRestoreMs) {
        s_pulseActive = false;
        if (!s_displayAsleep) {
            s_gfx->setBrightness(gizmoUiGetSettings().brightness);
        }
    }

    // Auto-sleep timer
    uint32_t timeoutMs = getSleepTimeoutMs(gizmoUiGetSettings().sleepTimeoutIdx);
    if (!s_displayAsleep && timeoutMs > 0 &&
        now >= s_wakeGraceUntil &&
        (now - s_lastActivityMs > timeoutMs)) {
        sleepDisplay();
    }
}

} // namespace

void setup() {
    Serial.begin(115200);
    Serial.println("Leo's Dino Adventures Gizmo booting...");

    // 1. Display init
    if (!s_gfx->begin()) {
        Serial.println("CO5300 display begin() failed!");
    }
    s_gfx->fillScreen(RGB565_BLACK);
    s_gfx->setBrightness(s_settings.brightness);

    // 2. Shared I2C bus
    Wire.begin(IIC_SDA, IIC_SCL, 400000);

    // 3. Touch controller (FT3168) - reset pin TP_RESET=GPIO9
    for (int retry = 0; retry < 3; ++retry) {
        if (s_touch->begin()) {
            s_touch->IIC_Write_Device_State(
                s_touch->Arduino_IIC_Touch::Device::TOUCH_POWER_MODE,
                s_touch->Arduino_IIC_Touch::Device_Mode::TOUCH_POWER_MONITOR);
            s_touchReady = true;
            break;
        }
        delay(200);
    }
    Serial.printf("Init Touch=%d ", s_touchReady ? 1 : 0);

    // 4. Power Management (AXP2101)
    if (s_power.begin(Wire, AXP2101_SLAVE_ADDRESS, IIC_SDA, IIC_SCL)) {
        s_telemetry.pmuReady = true;
        s_power.setPowerKeyPressOnTime(XPOWERS_POWERON_128MS);
        s_power.setPowerKeyPressOffTime(XPOWERS_POWEROFF_4S);
        s_power.enableWakeup();
        s_power.wakeupControl(XPOWERS_AXP2101_WAKEUP_PWROK_TO_LOW, true);
        s_power.wakeupControl(XPOWERS_AXP2101_WAKEUP_IRQ_PIN_TO_LOW, true);
        s_power.disableTSPinMeasure();
        s_power.disableIRQ(XPOWERS_AXP2101_ALL_IRQ);
        s_power.setChargeTargetVoltage(XPOWERS_AXP2101_CHG_VOL_4V2);
        s_power.clearIrqStatus();
        s_power.enableIRQ(XPOWERS_AXP2101_PKEY_SHORT_IRQ);
        s_power.enableBattDetection();
        s_power.enableBattVoltageMeasure();
        s_power.enableVbusVoltageMeasure();
        s_power.enableSystemVoltageMeasure();
    } else {
        Serial.println("AXP2101 not detected");
    }

    // 5. Real-Time Clock (PCF85063)
    if (s_rtc.begin(Wire, IIC_SDA, IIC_SCL)) {
        s_telemetry.rtcReady = true;
        RTC_DateTime dt = s_rtc.getDateTime();
        if (dt.getYear() < 2025 || dt.getYear() > 2099) {
            seedCompileTimeRtc();
        }
    } else {
        Serial.println("PCF85063 RTC not detected");
    }

    // 6. 6-Axis IMU (QMI8658)
    if (s_qmi.begin(Wire, QMI8658_L_SLAVE_ADDRESS, IIC_SDA, IIC_SCL)) {
        s_telemetry.imuReady = true;
        s_qmi.configAccelerometer(SensorQMI8658::ACC_RANGE_4G,
                                  SensorQMI8658::ACC_ODR_125Hz,
                                  SensorQMI8658::LPF_MODE_0);
        s_qmi.enableAccelerometer();
    } else {
        Serial.println("QMI8658 IMU not detected");
    }

    // 7. Optional MicroSD card
    gizmoSdInitMutex();
    SD_MMC.setPins(SDMMC_CLK, SDMMC_CMD, SDMMC_DATA);
    if (gizmoSdLock(1500)) {
        g_sdCardMounted = SD_MMC.begin("/sdcard", true, false);
        gizmoSdUnlock();
    } else {
        g_sdCardMounted = false;
    }
    s_telemetry.sdReady = g_sdCardMounted;

    // 8. Audio (ES8311 + I2S)
    bool audioOk = gizmoAudioInit();
    if (audioOk) {
        gizmoAudioSetVolume(s_settings.volume, s_settings.muted);
    } else {
        Serial.println("ES8311 audio init failed");
    }
    Serial.printf("PMU=%d RTC=%d IMU=%d SD=%d Audio=%d\n",
                  s_telemetry.pmuReady ? 1 : 0,
                  s_telemetry.rtcReady ? 1 : 0,
                  s_telemetry.imuReady ? 1 : 0,
                  s_telemetry.sdReady ? 1 : 0,
                  audioOk ? 1 : 0);

    // 9. LVGL 9 init (partial DMA buffer in internal RAM)
    lv_init();
    lv_tick_set_cb(lvTickCb);

    const size_t bufPixels = LCD_WIDTH * 80;
    s_drawBuf = static_cast<lv_color_t *>(
        heap_caps_malloc(bufPixels * sizeof(lv_color_t), MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));
    if (!s_drawBuf) {
        s_drawBuf = static_cast<lv_color_t *>(
            heap_caps_malloc(bufPixels * sizeof(lv_color_t), MALLOC_CAP_8BIT));
    }

    s_disp = lv_display_create(LCD_WIDTH, LCD_HEIGHT);
    lv_display_set_flush_cb(s_disp, dispFlushCb);
    lv_display_set_buffers(s_disp, s_drawBuf, nullptr, bufPixels * sizeof(lv_color_t),
                           LV_DISPLAY_RENDER_MODE_PARTIAL);
    lv_display_add_event_cb(s_disp, rounderEventCb, LV_EVENT_INVALIDATE_AREA, nullptr);

    lv_indev_t *indev = lv_indev_create();
    lv_indev_set_type(indev, LV_INDEV_TYPE_POINTER);
    lv_indev_set_read_cb(indev, touchpadReadCb);

    GizmoCallbacks cbs = {
        .onSetBrightness = cbSetBrightness,
        .onSetVolume = cbSetVolume,
        .onAdjustRtc = cbAdjustRtc,
        .onTriggerScreenPulse = cbTriggerScreenPulse,
        .onPowerOff = cbPowerOff
    };
    gizmoUiInit(s_settings, cbs);

    s_lastActivityMs = millis();
    Serial.println("Leo's Dino Adventures Gizmo ready!");
    gizmoUiStartSdLoad();
    gizmoAudioPlay(SoundId::BOOT_CHIME);
}

void loop() {
    pollSensorsAndTelemetry();
    if (!s_displayAsleep) {
        lv_timer_handler();
    }
    delay(5);
}
