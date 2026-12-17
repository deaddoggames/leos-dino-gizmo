#include "gizmo_png_decode.h"
#include <lvgl.h>
#include "../lib/lvgl/src/libs/lodepng/lodepng.h"

uint32_t gizmoPngDecodeDrawBuf(const uint8_t *pngData, size_t pngSize,
                               void **outDrawBuf, uint32_t *outWidth,
                               uint32_t *outHeight) {
    if (!pngData || !outDrawBuf || !outWidth || !outHeight) return 1;
    *outDrawBuf = NULL;
    *outWidth = 0;
    *outHeight = 0;
    unsigned width = 0;
    unsigned height = 0;
    unsigned char *pixels = NULL;
    unsigned error = lodepng_decode32(&pixels, &width, &height,
                                      pngData, pngSize);
    *outDrawBuf = pixels;
    *outWidth = width;
    *outHeight = height;
    return error;
}

void gizmoPngFreeDrawBuf(void *drawBuf) {
    lv_draw_buf_destroy((lv_draw_buf_t *)drawBuf);
}
