set(dryspool_src "${CMAKE_CURRENT_LIST_DIR}/../src")
zephyr_include_directories("${dryspool_src}/diagnostics")
target_link_libraries(app INTERFACE "-Wl,--require-defined=g_memfault_build_id")
target_sources(app PRIVATE "${dryspool_src}/ota/memfault_update.c"
                           "${dryspool_src}/ota/update_reboot.c")
target_sources_ifdef(CONFIG_SAMPLE_MEMFAULT_BUTTONS app PRIVATE
                     "${dryspool_src}/diagnostics/memfault_buttons.c")

# One reservation protects SDK FOTA state across web, shell and periodic starts.
if(CONFIG_SAMPLE_MEMFAULT_FOTA)
  target_link_libraries(app INTERFACE "-Wl,--wrap=memfault_zephyr_fota_start")
  # Keep the SDK definition outside LTO so internal SDK callers cannot bind
  # directly to it before the linker's --wrap reservation is applied.
  set_source_files_properties(
    "${ZEPHYR_MEMFAULT_FIRMWARE_SDK_MODULE_DIR}/ports/zephyr/ncs/src/memfault_fota.c"
    TARGET_DIRECTORY ..__modules__lib__memfault-firmware-sdk__ports__zephyr
    PROPERTIES COMPILE_OPTIONS "-fno-lto")
endif()
