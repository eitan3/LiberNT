
list(APPEND SOURCE
    WNetConnection.c
    WNetDialog.c
    WNetEnum.c
    WNetFormatNetworkName.c
    testlist.c)

add_executable(mpr_apitest ${SOURCE})
target_link_libraries(mpr_apitest wine ${PSEH_LIB})
set_module_type(mpr_apitest win32cui)
add_importlibs(mpr_apitest mpr netapi32 advapi32 user32 msvcrt kernel32 ntdll)
add_rostests_file(TARGET mpr_apitest)
