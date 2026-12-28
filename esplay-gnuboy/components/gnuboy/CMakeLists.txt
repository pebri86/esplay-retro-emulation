set(srcs
    "cpu.c"
    "debug.c"
    "emu.c"
    "fastmem.c"
    "hw.c"
    "inflate.c"
    "lcd.c"
    "lcdc.c"
    "loader.c"
    "main.c"
    "mem.c"
    "rccmds.c"
    "rcfile.c"
    "rckeys.c"
    "rcvars.c"
    "refresh.c"
    "rtc.c"
    "save.c"
    "sound.c"
    "split.c")

idf_component_register(
    SRCS ${srcs}
    INCLUDE_DIRS "."
    REQUIRES hal-drivers)

target_compile_definitions(${COMPONENT_LIB} PRIVATE
    GNUBOY_NO_MINIZIP
    GNUBOY_NO_SCREENSHOT
    IS_LITTLE_ENDIAN)

target_compile_options(${COMPONENT_LIB} PRIVATE -O3 -std=gnu17 -Wno-error)
