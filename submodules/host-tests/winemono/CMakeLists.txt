# PROJECT:     LiberNT host-native tests
# LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
# PURPOSE:     Wine Mono preinstallation host test
# COPYRIGHT:   Copyright 2027 LiberNT

find_program(WINEMONO_PYTHON NAMES python3 python REQUIRED)
add_test(NAME winemono.preinstall COMMAND "${WINEMONO_PYTHON}" -B "${CMAKE_CURRENT_SOURCE_DIR}/preinstall.py" "${LIBERNT_HOST_SOURCE_ROOT}")
