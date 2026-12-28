
set(main_dir "${CMAKE_CURRENT_LIST_DIR}/../../components/appfs/bootloader_main")

idf_component_register(
    SRCS "${main_dir}/bootloader_start.c" "${main_dir}/appfs_flashfunctions_wrapper.c"
    INCLUDE_DIRS "${main_dir}" "${CMAKE_CURRENT_LIST_DIR}/../../components/appfs/include"
    REQUIRES bootloader bootloader_support appfs
)

target_link_libraries(${COMPONENT_LIB} INTERFACE
    "-Wl,--wrap=bootloader_flash_read"
    "-Wl,--wrap=bootloader_mmap"
    "-Wl,--wrap=bootloader_munmap"
    "-Wl,--wrap=bootloader_console_deinit"
)

if(IDF_VERSION_MAJOR GREATER_EQUAL 6)
    target_link_libraries(${COMPONENT_LIB} INTERFACE "-u bootloader_hooks_include")
endif()
