# PROJECT:     LiberNT host-native tests
# LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
# PURPOSE:     Check the default values of the options that programs of an image depend on
# COPYRIGHT:   Copyright 2027 LiberNT
#
# cmake -S . -B <empty dir> -DARCH=<arch> -DLIBERNT_SOURCE_DIR=<root>

cmake_minimum_required(VERSION 3.17)
project(defaults C)
include(CMakeDependentOption)
include(${LIBERNT_SOURCE_DIR}/sdk/cmake/config.cmake)

if(NOT ENABLE_LNTWEB)
    message(FATAL_ERROR "ENABLE_LNTWEB is off on ${ARCH}: mshtml has no lntweb.dll to show a page with")
endif()
