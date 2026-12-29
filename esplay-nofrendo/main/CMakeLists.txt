idf_component_register(
    SRCS "main.c"
    INCLUDE_DIRS "."
    REQUIRES nofrendo nofrendo-esp32 hal-drivers ugui esp_timer nvs_flash)

target_compile_options(${COMPONENT_LIB} PRIVATE -std=gnu17 -Wno-error)
