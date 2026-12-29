idf_component_register(
    SRCS "video_audio.c" "display_nes.c" "menu.c" "config.c"
    INCLUDE_DIRS "."
    REQUIRES nofrendo hal-drivers ugui esp_timer)

target_compile_options(${COMPONENT_LIB} PRIVATE -std=gnu17 -Wno-error)
