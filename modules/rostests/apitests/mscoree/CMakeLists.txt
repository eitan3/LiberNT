
list(APPEND SOURCE
    Contracts.c
    CorBindToRuntimeEx.c
    LegacyBinding.c
    Mono.c
    RequestedRuntime.c
    Runtime.c
    testlist.c)

add_executable(mscoree_apitest ${SOURCE})
target_link_libraries(mscoree_apitest uuid)
set_module_type(mscoree_apitest win32cui)
add_importlibs(mscoree_apitest ole32 advapi32 msvcrt kernel32 ntdll)
add_rostests_file(TARGET mscoree_apitest)
