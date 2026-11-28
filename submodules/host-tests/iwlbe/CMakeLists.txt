# PROJECT:     LiberNT host-native tests
# LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
# PURPOSE:     iwlbe boot builders and register sequences on a fake bus
# COPYRIGHT:   Copyright 2026 The LiberNT contributors

add_executable(iwlbe_rxhw t_rxhw.c)
target_include_directories(iwlbe_rxhw PRIVATE ${REACTOS_HOST_SOURCE_ROOT}/drivers/network/dd/iwlbe)
target_compile_options(iwlbe_rxhw PRIVATE -Wall -Wextra)
add_test(NAME iwlbe.rxhw COMMAND iwlbe_rxhw)
