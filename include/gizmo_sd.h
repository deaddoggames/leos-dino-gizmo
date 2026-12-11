#pragma once

#include <Arduino.h>

void gizmoSdInitMutex();
bool gizmoSdLock(uint32_t timeoutMs);
void gizmoSdUnlock();
bool gizmoSdRetry();
