
add_executable(smb-share smb-share.c smb-session.c)
set_module_type(smb-share win32cui UNICODE)
target_compile_definitions(smb-share PRIVATE _WINDOWS)
target_include_directories(smb-share PRIVATE ${REACTOS_SOURCE_DIR}/sdk/lib/3rdparty/libsmb2/include)
add_importlibs(smb-share smb2 ws2_32 bcrypt msvcrt kernel32)
add_cd_file(TARGET smb-share DESTINATION reactos/system32 FOR all)
