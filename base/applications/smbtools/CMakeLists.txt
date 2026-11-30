
add_executable(smb-share smb-share.c smb-session.c)
set_module_type(smb-share win32cui UNICODE)
target_compile_definitions(smb-share PRIVATE _WINDOWS)
target_include_directories(smb-share PRIVATE ${REACTOS_SOURCE_DIR}/sdk/lib/3rdparty/libsmb2/include)
add_importlibs(smb-share smb2 ws2_32 bcrypt msvcrt kernel32)
add_cd_file(TARGET smb-share DESTINATION reactos/system32 FOR all)

# Development check of the library's random source; built with the same private header as smb2.dll, not shipped.
add_executable(smb2-random-test smb2-random-test.c)
set_module_type(smb2-random-test win32cui)
target_compile_definitions(smb2-random-test PRIVATE _WINDOWS)
target_include_directories(smb2-random-test PRIVATE ${REACTOS_SOURCE_DIR}/sdk/lib/3rdparty/libsmb2/include
    ${REACTOS_SOURCE_DIR}/sdk/lib/3rdparty/libsmb2/lib)
add_importlibs(smb2-random-test smb2 msvcrt kernel32)
