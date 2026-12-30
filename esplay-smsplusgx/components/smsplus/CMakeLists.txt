set(srcs
    "config.c"
    "crc32.c"
    "error.c"
    "fileio.c"
    "hvc.c"
    "loadrom.c"
    "memz80.c"
    "pio.c"
    "render.c"
    "render_bp_lut.c"
    "render_lut.c"
    "sms.c"
    "state.c"
    "system.c"
    "tms.c"
    "tms_bp_expand.c"
    "tms_lookup.c"
    "tms_mc_lookup.c"
    "tms_obj_lut.c"
    "tms_txt_lookup.c"
    "vdp.c"
    "cpu/z80.c"
    "cpu/z80_SZHVC_add_table.c"
    "cpu/z80_SZHVC_sub_table.c"
    "sound/emu2413.c"
    "sound/fmintf.c"
    "sound/sn76489.c"
    "sound/sound.c"
    "sound/ym2413.c")

idf_component_register(
    SRCS ${srcs}
    INCLUDE_DIRS "." "cpu" "sound"
    REQUIRES hal-drivers)

target_compile_definitions(${COMPONENT_LIB} PRIVATE LSB_FIRST=1)
target_compile_options(${COMPONENT_LIB} PRIVATE -O3 -std=gnu17 -Wno-error -fcommon)
