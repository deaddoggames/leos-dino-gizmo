#include "gizmo_ui_internal.h"

namespace gizmo_ui_internal {

char *duplicateDinoString(const char *text) {
    if (!text) text = "";
    size_t size = strlen(text) + 1;
    char *copy = static_cast<char *>(heap_caps_malloc(size, MALLOC_CAP_8BIT));
    if (!copy) return const_cast<char *>("");
    memcpy(copy, text, size);
    s_dinoOwnedStrings.push_back(copy);
    return copy;
}

uint32_t parseHexColor(const char *text, uint32_t fallback) {
    if (!text) return fallback;
    char *end = nullptr;
    unsigned long parsed = strtoul(text[0] == '#' ? text + 1 : text, &end, 16);
    return end && end != (text[0] == '#' ? text + 1 : text) ? static_cast<uint32_t>(parsed) : fallback;
}

SoundId parseDinoSound(const char *id) {
    if (!id) return SoundId::DINO_TREX;
    if (strcmp(id, "triceratops") == 0) return SoundId::DINO_TRICERATOPS;
    if (strcmp(id, "diplodocus") == 0) return SoundId::DINO_DIPLODOCUS;
    if (strcmp(id, "stegosaurus") == 0) return SoundId::DINO_STEGOSAURUS;
    if (strcmp(id, "raptor") == 0) return SoundId::DINO_RAPTOR;
    if (strcmp(id, "pteranodon") == 0) return SoundId::DINO_PTERANODON;
    if (strcmp(id, "ankylosaurus") == 0) return SoundId::DINO_ANKYLOSAURUS;
    if (strcmp(id, "spinosaurus") == 0) return SoundId::DINO_SPINOSAURUS;
    return SoundId::DINO_TREX;
}

size_t findJsonText(const char *json, size_t jsonSize,
                    size_t start, size_t end, const char *needle) {
    if (!json || !needle) return jsonSize;
    size_t needleSize = strlen(needle);
    if (needleSize == 0 || start > end || needleSize > end - start) return jsonSize;
    for (size_t i = start; i + needleSize <= end; ++i) {
        if (memcmp(json + i, needle, needleSize) == 0) return i;
    }
    return jsonSize;
}

bool jsonStringValue(const char *json, size_t jsonSize,
                     size_t objectStart, size_t objectEnd,
                     const char *key, char *out, size_t outSize,
                     const char *fallback) {
    if (!json || !key || !out || outSize == 0) return false;
    char needle[32];
    snprintf(needle, sizeof(needle), "\"%s\"", key);
    size_t keyPos = findJsonText(json, jsonSize, objectStart, objectEnd, needle);
    if (keyPos >= jsonSize) {
        strlcpy(out, fallback ? fallback : "", outSize);
        return false;
    }

    size_t pos = keyPos + strlen(needle);
    while (pos < objectEnd && json[pos] != ':') ++pos;
    ++pos;
    while (pos < objectEnd && (json[pos] == ' ' || json[pos] == '\t' || json[pos] == '\r' || json[pos] == '\n')) ++pos;
    if (pos >= objectEnd || json[pos] != '"') {
        strlcpy(out, fallback ? fallback : "", outSize);
        return false;
    }

    ++pos;
    size_t written = 0;
    while (pos < objectEnd && json[pos] != '"' && written + 1 < outSize) {
        if (json[pos] == '\\' && pos + 1 < objectEnd) {
            ++pos;
            char escaped = json[pos];
            if (escaped == 'n') escaped = '\n';
            else if (escaped == 'r') escaped = '\r';
            else if (escaped == 't') escaped = '\t';
            else if (escaped == 'u') {
                ++pos;
                while (pos + 3 < objectEnd && pos < jsonSize &&
                       json[pos] != '"' ) break;
            }
            out[written++] = escaped;
        } else {
            out[written++] = json[pos];
        }
        ++pos;
    }
    out[written] = '\0';
    return written > 0;
}

uint8_t *readSdFileBounded(const char *path, size_t maxSize, uint32_t timeoutMs,
                           size_t *outSize, char *statusText, size_t statusTextSize) {
    if (!g_sdCardMounted || !path || !outSize) return nullptr;
    *outSize = 0;
    if (!gizmoSdLock(timeoutMs)) {
        snprintf(statusText, statusTextSize, "SD Card: bus busy");
        return nullptr;
    }

    uint32_t started = millis();
    Serial.printf("SD read: checking %s\n", path);
    if (!SD_MMC.exists(path)) {
        snprintf(statusText, statusTextSize, "SD Card: file missing");
        gizmoSdUnlock();
        return nullptr;
    }

    File file = SD_MMC.open(path, FILE_READ);
    if (!file) {
        snprintf(statusText, statusTextSize, "SD Card: file open failed");
        gizmoSdUnlock();
        return nullptr;
    }

    size_t size = file.size();
    Serial.printf("SD read: opened %s size=%u\n", path, static_cast<unsigned>(size));
    if (size == 0 || size > maxSize) {
        file.close();
        snprintf(statusText, statusTextSize,
                 "SD Card: invalid file size (%u bytes)", static_cast<unsigned>(size));
        gizmoSdUnlock();
        return nullptr;
    }

    uint8_t *data = static_cast<uint8_t *>(
        heap_caps_malloc(size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (!data) {
        data = static_cast<uint8_t *>(heap_caps_malloc(size, MALLOC_CAP_8BIT));
    }
    if (!data) {
        file.close();
        snprintf(statusText, statusTextSize, "SD Card: out of memory");
        gizmoSdUnlock();
        return nullptr;
    }

    size_t offset = 0;
    while (offset < size) {
        if (millis() - started >= timeoutMs) {
            heap_caps_free(data);
            file.close();
            snprintf(statusText, statusTextSize, "SD Card: read timed out");
            gizmoSdUnlock();
            return nullptr;
        }

        size_t remaining = size - offset;
        size_t chunk = remaining > 512 ? 512 : remaining;
        int got = file.read(data + offset, chunk);
        if (got <= 0) {
            heap_caps_free(data);
            file.close();
            snprintf(statusText, statusTextSize, "SD Card: read failed");
            gizmoSdUnlock();
            return nullptr;
        }
        offset += static_cast<size_t>(got);
    }

    file.close();
    gizmoSdUnlock();
    *outSize = size;
    Serial.printf("SD read: loaded %s bytes=%u elapsed=%lu ms\n",
                  path, static_cast<unsigned>(size),
                  static_cast<unsigned long>(millis() - started));
    return data;
}

bool loadDinoDexFromSd() {
    if (!g_sdCardMounted) {
        snprintf(s_sdStatusText, sizeof(s_sdStatusText),
                 "SD Card: none (built-in data)");
        return false;
    }

    size_t size = 0;
    char *jsonData = reinterpret_cast<char *>(
        readSdFileBounded("/dino/dex.json", 128 * 1024, 1500,
                          &size, s_sdStatusText, sizeof(s_sdStatusText)));
    if (!jsonData) return false;

    char *json = static_cast<char *>(heap_caps_malloc(size + 1, MALLOC_CAP_8BIT));
    if (!json) {
        heap_caps_free(jsonData);
        snprintf(s_sdStatusText, sizeof(s_sdStatusText),
                 "SD Card: out of memory");
        return false;
    }
    memcpy(json, jsonData, size);
    heap_caps_free(jsonData);
    json[size] = '\0';
    Serial.println("Dino-Dex: copied JSON to app memory");

    std::vector<DinoEntry> loaded;
    loaded.reserve(64);
    size_t searchPos = 0;
    for (uint8_t i = 0; i < 64; ++i) {
        size_t idPos = findJsonText(json, size, searchPos, size, "\"id\"");
        if (idPos >= size) break;
        size_t objectStart = idPos;
        while (objectStart > 0 && json[objectStart] != '{') --objectStart;
        size_t objectEnd = idPos;
        while (objectEnd < size && json[objectEnd] != '}') ++objectEnd;
        if (objectStart >= objectEnd) break;

        char id[32] = "dino";
        char name[48] = "Unknown Dinosaur";
        char nickname[48] = "Mystery Creature";
        char era[48] = "Unknown Era";
        char diet[48] = "Unknown Diet";
        char sizeText[48] = "Unknown Size";
        char fact[160] = "No fact is available for this dinosaur.";
        char accentText[16] = "#40C4FF";
        char badgeText[16] = "#0D2433";
        char soundText[32] = "trex";
        jsonStringValue(json, size, objectStart, objectEnd, "id", id, sizeof(id), "dino");
        jsonStringValue(json, size, objectStart, objectEnd, "name", name, sizeof(name), "Unknown Dinosaur");
        jsonStringValue(json, size, objectStart, objectEnd, "nickname", nickname, sizeof(nickname), "Mystery Creature");
        jsonStringValue(json, size, objectStart, objectEnd, "era", era, sizeof(era), "Unknown Era");
        jsonStringValue(json, size, objectStart, objectEnd, "diet", diet, sizeof(diet), "Unknown Diet");
        jsonStringValue(json, size, objectStart, objectEnd, "size", sizeText, sizeof(sizeText), "Unknown Size");
        if (sizeText[0] == '\0') {
            jsonStringValue(json, size, objectStart, objectEnd, "sizeText", sizeText, sizeof(sizeText), "Unknown Size");
        }
        jsonStringValue(json, size, objectStart, objectEnd, "fact", fact, sizeof(fact), "No fact is available for this dinosaur.");
        jsonStringValue(json, size, objectStart, objectEnd, "accent", accentText, sizeof(accentText), "#40C4FF");
        jsonStringValue(json, size, objectStart, objectEnd, "badge", badgeText, sizeof(badgeText), "#0D2433");
        jsonStringValue(json, size, objectStart, objectEnd, "sound", soundText, sizeof(soundText), "trex");
        jsonStringValue(json, size, objectStart, objectEnd, "roar", soundText, sizeof(soundText), soundText);

        DinoEntry entry = {
            duplicateDinoString(id),
            duplicateDinoString(name),
            duplicateDinoString(nickname),
            duplicateDinoString(era),
            duplicateDinoString(diet),
            duplicateDinoString(sizeText),
            duplicateDinoString(fact),
            parseHexColor(accentText, 0x40C4FF),
            parseHexColor(badgeText, 0x0D2433),
            parseDinoSound(soundText)
        };
        loaded.push_back(entry);
        searchPos = objectEnd + 1;
    }
    heap_caps_free(json);

    if (loaded.empty()) {
        snprintf(s_sdStatusText, sizeof(s_sdStatusText),
                 "SD Card: no valid dinosaur entries");
        return false;
    }
    Serial.printf("Dino-Dex: constructed %u entries\n",
                  static_cast<unsigned>(loaded.size()));
    s_dinosaurs.swap(loaded);
    snprintf(s_sdStatusText, sizeof(s_sdStatusText),
             "SD Card: OK - %u dinosaurs loaded",
             static_cast<unsigned>(s_dinosaurs.size()));
    Serial.printf("Dino-Dex: loaded %u entries from SD card\n", static_cast<unsigned>(s_dinosaurs.size()));
    return true;
}

void sdLoaderTask(void *param) {
    (void)param;
    if (!loadDinoDexFromSd()) {
        Serial.println("Dino-Dex: using built-in dinosaur data");
    }
    s_sdLoaderFinished = true;
    s_sdUiRefreshPending = true;
    s_sdLoaderTask = nullptr;
    gizmoAudioPlay(SoundId::BOOT_CHIME);
    vTaskDelete(nullptr);
}

void sdLoaderSupervisorTask(void *param) {
    (void)param;
    uint32_t started = millis();
    while (!s_sdLoaderFinished && millis() - started < 5000) {
        vTaskDelay(pdMS_TO_TICKS(50));
    }

    if (!s_sdLoaderFinished) {
        g_sdCardMounted = false;
        snprintf(s_sdStatusText, sizeof(s_sdStatusText),
                 "SD Card: operation timed out");
        s_dinosaurs.clear();
        s_sdLoaderFinished = true;
        s_sdUiRefreshPending = true;
        Serial.println("Dino-Dex: SD operation timed out; using built-in data");
        gizmoAudioPlay(SoundId::BOOT_CHIME);
    }
    vTaskDelete(nullptr);
}

void startSdLoaderTasks() {
    s_sdLoaderFinished = false;
    s_sdUiRefreshPending = false;
    if (!g_sdCardMounted) {
        snprintf(s_sdStatusText, sizeof(s_sdStatusText),
                 "SD Card: none (built-in data)");
        s_sdLoaderFinished = true;
        s_sdUiRefreshPending = true;
        gizmoAudioPlay(SoundId::BOOT_CHIME);
        return;
    }

    snprintf(s_sdStatusText, sizeof(s_sdStatusText),
             "SD Card: loading...");
    xTaskCreatePinnedToCore(sdLoaderTask, "sd_dino_loader", 32768,
                            nullptr, 1, &s_sdLoaderTask, 1);
    xTaskCreatePinnedToCore(sdLoaderSupervisorTask, "sd_loader_watch",
                            4096, nullptr, 1, nullptr, 1);
}

size_t dinoCount() { return s_dinosaurs.empty() ? kDinoCount : s_dinosaurs.size(); }
const DinoEntry &dinoAt(size_t index) {
    if (s_dinosaurs.empty()) return kDinosaurs[index];
    return s_dinosaurs[index];
}

} // namespace gizmo_ui_internal
