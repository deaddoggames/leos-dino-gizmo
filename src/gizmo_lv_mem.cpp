#include <lvgl.h>
#include <esp_heap_caps.h>

extern "C" void lv_mem_init(void) {
}

extern "C" void lv_mem_deinit(void) {
}

extern "C" void *lv_malloc_core(size_t size) {
    void *memory = heap_caps_malloc(
        size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!memory) {
        memory = heap_caps_malloc(size, MALLOC_CAP_8BIT);
    }
    return memory;
}

extern "C" void *lv_realloc_core(void *ptr, size_t size) {
    void *memory = heap_caps_realloc(
        ptr, size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!memory && size > 0) {
        memory = heap_caps_realloc(ptr, size, MALLOC_CAP_8BIT);
    }
    return memory;
}

extern "C" void lv_free_core(void *ptr) {
    heap_caps_free(ptr);
}

extern "C" void lv_mem_monitor_core(lv_mem_monitor_t *monitor) {
    if (!monitor) return;
    size_t total = heap_caps_get_total_size(MALLOC_CAP_SPIRAM);
    size_t free = heap_caps_get_free_size(MALLOC_CAP_SPIRAM);
    monitor->total_size = total;
    monitor->free_size = free;
    monitor->free_biggest_size =
        heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM);
    monitor->used_cnt = 0;
    monitor->free_cnt = 0;
    monitor->max_used = total > free ? total - free : 0;
    monitor->used_pct = total > 0
        ? static_cast<uint8_t>((monitor->max_used * 100) / total)
        : 0;
    monitor->frag_pct = 0;
}

extern "C" lv_result_t lv_mem_test_core(void) {
    return LV_RESULT_OK;
}
