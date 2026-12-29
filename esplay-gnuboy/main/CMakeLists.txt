idf_component_register(
    SRCS "main.c" "display_gb.c" "menu.c" "config.c"
    INCLUDE_DIRS "."
    REQUIRES gnuboy hal-drivers ugui esp_timer nvs_flash)
