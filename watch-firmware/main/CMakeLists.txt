idf_component_register(
    SRCS "main.c" "board.c" "audio.c" "storage.c" "net.c" "settings.c" "ui.c" "assets.c" "character.c" "app.c" "web.c" "taskdb.c" "sched_store.c" "eventlog.c"
         "drivers/axp2101.c" "drivers/qmi8658.c"
         "fonts/font_baloo_150.c" "fonts/font_baloo_64.c" "fonts/font_baloo_44.c"
    INCLUDE_DIRS "."
    EMBED_TXTFILES "setup_page.html" "index.html"
    REQUIRES core dns_server esp_driver_gpio esp_driver_i2c esp_psram spi_flash nvs_flash esp_wifi esp_netif
             esp_http_server esp_timer app_update json)

# LittleFS image from fs_image/ (girl) or fs_image_boy/ (boy), staged by scripts/build_fs.py --edition,
# flashed together with the app
if(CONFIG_WATCH_EDITION_BOY)
    set(fs_dir ${PROJECT_DIR}/fs_image_boy)
else()
    set(fs_dir ${PROJECT_DIR}/fs_image)
endif()
if(EXISTS ${fs_dir})
    littlefs_create_partition_image(storage ${fs_dir} FLASH_IN_PROJECT)
endif()
