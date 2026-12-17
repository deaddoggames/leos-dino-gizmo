#pragma once

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

uint32_t gizmoPngDecodeDrawBuf(const uint8_t *pngData, size_t pngSize,
                               void **outDrawBuf, uint32_t *outWidth,
                               uint32_t *outHeight);
void gizmoPngFreeDrawBuf(void *drawBuf);

#ifdef __cplusplus
}
#endif
