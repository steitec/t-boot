# The boot state records are shared with T-Boot.
set(boot_state "${CMAKE_CURRENT_LIST_DIR}/../../../lib/BootState/src")
idf_component_register(SRCS "bootloader_start.c" "${boot_state}/boot_state.c"
                       INCLUDE_DIRS "${boot_state}"
                       REQUIRES bootloader bootloader_support spi_flash)

idf_build_get_property(target IDF_TARGET)
# Use the linker scripts of the stock bootloader.
set(scripts "${IDF_PATH}/components/bootloader/subproject/main/ld/${target}/bootloader.ld"
            "${IDF_PATH}/components/bootloader/subproject/main/ld/${target}/bootloader.rom.ld")
target_linker_script(${COMPONENT_LIB} INTERFACE "${scripts}")
