# PROJECT:     LiberNT host-native tests
# LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
# PURPOSE:     the WLAN service's BSS-to-profile matching rule (match.h), free of Windows headers
# COPYRIGHT:   Copyright 2026 The LiberNT contributors

set(WLANSVC_DIR ${REACTOS_HOST_SOURCE_ROOT}/base/services/wlansvc)

add_executable(wlansvc_match t_match.c)
target_include_directories(wlansvc_match PRIVATE ${WLANSVC_DIR})
target_compile_options(wlansvc_match PRIVATE -Wall -Wextra)
add_test(NAME wlansvc.match COMMAND wlansvc_match)
