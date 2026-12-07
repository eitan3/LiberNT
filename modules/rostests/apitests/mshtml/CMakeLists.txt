
list(APPEND SOURCE
    Embed.cpp
    testlist.c)

add_executable(mshtml_apitest ${SOURCE})
set_module_type(mshtml_apitest win32cui)
target_link_libraries(mshtml_apitest uuid)
add_importlibs(mshtml_apitest oleaut32 ole32 user32 msvcrt kernel32)
add_rostests_file(TARGET mshtml_apitest)
