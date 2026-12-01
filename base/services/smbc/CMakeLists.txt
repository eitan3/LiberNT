include_directories(${REACTOS_SOURCE_DIR}/drivers/filesystems/mrxsmb)

list(APPEND SOURCE
    service.c
    engine.c
    config.c
    discovery.c
    discovery_core.h
    smbc_servers.c
    smbc_console.c
    servers.h
    smbc.h)

add_executable(smbc ${SOURCE} smbc.rc)
set_module_type(smbc win32cui)
target_compile_definitions(smbc PRIVATE _WINDOWS)
target_include_directories(smbc PRIVATE ${REACTOS_SOURCE_DIR}/sdk/lib/3rdparty/libsmb2/include)
add_importlibs(smbc advapi32 msvcrt ws2_32 iphlpapi rpcrt4 smb2 kernel32)

add_cd_file(TARGET smbc DESTINATION reactos/system32 FOR all)
add_registry_inf(smbc_reg.inf)
