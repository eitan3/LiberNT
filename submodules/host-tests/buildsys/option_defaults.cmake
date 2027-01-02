# PROJECT:     LiberNT host-native tests
# LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
# PURPOSE:     Configure the defaults project from an empty directory for each architecture
# COPYRIGHT:   Copyright 2027 LiberNT
#
# cmake -DSOURCE=<defaults> -DROOT=<root of the source tree> -DWORK=<scratch directory> -P option_defaults.cmake

cmake_minimum_required(VERSION 3.17)
file(REMOVE_RECURSE "${WORK}")
foreach(Arch i386 amd64 arm64)
    execute_process(COMMAND "${CMAKE_COMMAND}" -S "${SOURCE}" -B "${WORK}/${Arch}" -DARCH=${Arch} "-DLIBERNT_SOURCE_DIR=${ROOT}"
        OUTPUT_QUIET RESULT_VARIABLE Result)
    if(NOT Result EQUAL 0)
        message(SEND_ERROR "The defaults for ${Arch} are wrong")
    endif()
endforeach()
