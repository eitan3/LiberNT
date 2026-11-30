include_directories(${REACTOS_SOURCE_DIR}/drivers/filesystems/mrxsmb)

list(APPEND SOURCE
    service.c)

add_executable(smbc ${SOURCE} smbc.rc)
set_module_type(smbc win32cui)
add_importlibs(smbc advapi32 msvcrt kernel32)

add_cd_file(TARGET smbc DESTINATION reactos/system32 FOR all)
add_registry_inf(smbc_reg.inf)
