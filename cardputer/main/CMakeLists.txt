idf_component_register(
    SRCS "oguz_board.c" "oguz_audio.c" "oguz_input.c" "oguz_lvgl.c" "oguz_preferences.c" "oguz_shell.c" "app_main.c"
    INCLUDE_DIRS "include"
    REQUIRES driver esp_lcd esp_timer esp_wifi nvs nvs_flash lvgl
)
