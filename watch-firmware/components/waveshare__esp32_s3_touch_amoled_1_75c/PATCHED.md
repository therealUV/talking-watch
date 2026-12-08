Vendored copy of waveshare/esp32_s3_touch_amoled_1_75c 3.x (overrides the managed component).
Only change: LVGL draw buffers in internal DMA RAM (24 lines, double-buffered) instead of PSRAM,
see esp32_s3_touch_amoled_1_75c.c "talking-watch patch". Reason: PSRAM draw buffers need an internal
bounce buffer per SPI flush, which cannot be allocated once Wi-Fi is running.
