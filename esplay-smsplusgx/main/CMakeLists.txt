idf_component_register(
    SRCS "main.c" "display_sms.c" "menu.c" "sms_config.c"
    INCLUDE_DIRS "."
    REQUIRES smsplus hal-drivers ugui esp_timer nvs_flash)

target_compile_options(${COMPONENT_LIB} PRIVATE -std=gnu17 -Wno-error -fcommon)
