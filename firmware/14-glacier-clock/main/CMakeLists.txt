idf_component_register(SRCS "clock_portal.c" "portal_render.c" "app_main.c" "board_display.c" "clock_render.c" "clock_assets.c" "clock_visual_assets.c"
    "board_touch.c" "music_player.c" "music_logic.c" "music_render.c" "clock_timeparse.c" "clock_location.c" "clock_model.c" "clock_network.c" "clock_weather.c" "device_console.c"
    EMBED_TXTFILES "portal.html"
    INCLUDE_DIRS "."
    REQUIRES lvgl esp_lcd esp_driver_spi esp_driver_gpio esp_driver_ledc esp_driver_i2c
    esp_driver_usb_serial_jtag esp_timer esp_wifi esp_event esp_netif nvs_flash
    esp_http_server esp_http_client mbedtls json lwip esp-libhelix-mp3 fatfs sdmmc esp_driver_sdmmc esp_driver_i2s)
