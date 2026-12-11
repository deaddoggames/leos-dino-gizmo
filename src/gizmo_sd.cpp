#include "gizmo_sd.h"

#include <SD_MMC.h>
#include "pin_config.h"

static SemaphoreHandle_t s_sdMutex = nullptr;

void gizmoSdInitMutex() {
    if (!s_sdMutex) {
        s_sdMutex = xSemaphoreCreateMutex();
    }
}

bool gizmoSdLock(uint32_t timeoutMs) {
    if (!s_sdMutex) gizmoSdInitMutex();
    return s_sdMutex &&
           xSemaphoreTake(s_sdMutex, pdMS_TO_TICKS(timeoutMs)) == pdTRUE;
}

void gizmoSdUnlock() {
    if (s_sdMutex) xSemaphoreGive(s_sdMutex);
}

bool gizmoSdRetry() {
    if (!gizmoSdLock(1500)) return false;
    SD_MMC.end();
    SD_MMC.setPins(SDMMC_CLK, SDMMC_CMD, SDMMC_DATA);
    bool mounted = SD_MMC.begin("/sdcard", true);
    gizmoSdUnlock();
    return mounted;
}
