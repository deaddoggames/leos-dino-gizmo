#include <Arduino.h>
#include <SD_MMC.h>

#include "pin_config.h"

void listDirectory(const char *path, uint8_t depth) {
    File root = SD_MMC.open(path);
    if (!root) {
        Serial.printf("OPEN DIR FAILED: %s\n", path);
        return;
    }
    if (!root.isDirectory()) {
        Serial.printf("NOT A DIRECTORY: %s\n", path);
        root.close();
        return;
    }

    Serial.printf("DIR: %s\n", path);
    File entry = root.openNextFile();
    while (entry) {
        if (entry.isDirectory()) {
            Serial.printf("  DIR  %s\n", entry.name());
            if (depth > 0) listDirectory(entry.path(), depth - 1);
        } else {
            Serial.printf("  FILE %s  %u bytes\n",
                          entry.name(), static_cast<unsigned>(entry.size()));
        }
        entry.close();
        entry = root.openNextFile();
    }
    root.close();
}

void setup() {
    Serial.begin(115200);
    delay(1000);

    Serial.println();
    Serial.println("WAVESHARE STOCK-STYLE SD TEST");
    SD_MMC.setPins(SDMMC_CLK, SDMMC_CMD, SDMMC_DATA);

    uint32_t started = millis();
    bool mounted = SD_MMC.begin("/sdcard", true);
    Serial.printf("begin=%d elapsed=%lu ms\n",
                  mounted ? 1 : 0,
                  static_cast<unsigned long>(millis() - started));

    if (!mounted) {
        Serial.println("CARD MOUNT FAILED");
        return;
    }

    uint8_t type = SD_MMC.cardType();
    Serial.printf("cardType=%u cardSize=%llu MB\n",
                  type,
                  static_cast<unsigned long long>(SD_MMC.cardSize() / (1024ULL * 1024ULL)));
    Serial.printf("total=%llu MB used=%llu MB\n",
                  static_cast<unsigned long long>(SD_MMC.totalBytes() / (1024ULL * 1024ULL)),
                  static_cast<unsigned long long>(SD_MMC.usedBytes() / (1024ULL * 1024ULL)));

    listDirectory("/", 2);

    const char *dexPath = "/dino/dex.json";
    started = millis();
    bool exists = SD_MMC.exists(dexPath);
    Serial.printf("exists(%s)=%d elapsed=%lu ms\n",
                  dexPath, exists ? 1 : 0,
                  static_cast<unsigned long>(millis() - started));

    if (exists) {
        started = millis();
        File file = SD_MMC.open(dexPath, FILE_READ);
        Serial.printf("open elapsed=%lu ms valid=%d size=%u\n",
                      static_cast<unsigned long>(millis() - started),
                      file ? 1 : 0,
                      file ? static_cast<unsigned>(file.size()) : 0);
        if (file) {
            char buffer[65] = {};
            started = millis();
            size_t read = file.read(reinterpret_cast<uint8_t *>(buffer), 64);
            Serial.printf("read64 elapsed=%lu ms read=%u header=%.*s\n",
                          static_cast<unsigned long>(millis() - started),
                          static_cast<unsigned>(read),
                          static_cast<int>(read),
                          buffer);
            file.close();
        }
    }

    Serial.println("TEST COMPLETE");
}

void loop() {
    delay(1000);
}
