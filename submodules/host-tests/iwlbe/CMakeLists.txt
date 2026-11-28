# PROJECT:     LiberNT host-native tests
# LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
# PURPOSE:     iwlbe boot builders and register sequences on a fake bus
# COPYRIGHT:   Copyright 2026 The LiberNT contributors

set(IWLBE_DIR ${REACTOS_HOST_SOURCE_ROOT}/drivers/network/dd/iwlbe)

add_executable(iwlbe_rxhw t_rxhw.c)
target_include_directories(iwlbe_rxhw PRIVATE ${IWLBE_DIR})
target_compile_options(iwlbe_rxhw PRIVATE -Wall -Wextra)
add_test(NAME iwlbe.rxhw COMMAND iwlbe_rxhw)

add_executable(iwlbe_ctxt t_ctxt.c)
target_include_directories(iwlbe_ctxt PRIVATE ${IWLBE_DIR})
target_compile_options(iwlbe_ctxt PRIVATE -Wall -Wextra)
add_test(NAME iwlbe.ctxt COMMAND iwlbe_ctxt)

# the parser itself against the image the tree ships (the shim ntddk.h of this directory
# stands in for the kernel header the parser includes)
add_executable(iwlbe_fwparse t_fwparse.c)
target_include_directories(iwlbe_fwparse PRIVATE ${CMAKE_CURRENT_SOURCE_DIR} ${IWLBE_DIR})
target_compile_definitions(iwlbe_fwparse PRIVATE
    IWL_UCODE_IMAGE="${IWLBE_DIR}/fw/iwlwifi-gl-c0-fm-c0-c109.ucode")
target_compile_options(iwlbe_fwparse PRIVATE -Wall -Wextra)
add_test(NAME iwlbe.fwparse COMMAND iwlbe_fwparse)
