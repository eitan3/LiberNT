# PROJECT:     LiberNT host-native tests
# LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
# PURPOSE:     Build the image signature tests
# COPYRIGHT:   Copyright 2026 LiberNT

set(CI_MBEDTLS_SOURCE
    asn1parse.c asn1write.c bignum.c bignum_core.c constant_time.c md.c oid.c pk.c pk_wrap.c pkparse.c
    platform_util.c rsa.c rsa_alt_helpers.c sha1.c sha256.c sha512.c x509.c x509_crt.c)
list(TRANSFORM CI_MBEDTLS_SOURCE PREPEND "${LIBERNT_HOST_SOURCE_ROOT}/dll/3rdparty/mbedtls/")

add_library(ci_mbedtls OBJECT ${CI_MBEDTLS_SOURCE})
target_include_directories(ci_mbedtls PUBLIC
    ${LIBERNT_HOST_SOURCE_ROOT}/sdk/lib/ci
    ${LIBERNT_HOST_SOURCE_ROOT}/sdk/include
    ${LIBERNT_HOST_SOURCE_ROOT}/sdk/include/libernt/libs)
target_compile_definitions(ci_mbedtls PUBLIC MBEDTLS_CONFIG_FILE="ci_config.h" PRIVATE MBEDTLS_TEST_SW_INET_PTON)
target_compile_options(ci_mbedtls PRIVATE -O2)

add_executable(ci_timestamp_chain t_timestamp_chain.c)
target_link_libraries(ci_timestamp_chain PRIVATE ci_mbedtls)
target_compile_definitions(ci_timestamp_chain PRIVATE CI_FIXTURES="${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_options(ci_timestamp_chain PRIVATE -Wall -Wno-unused-function)
add_test(NAME ci.timestamp_chain COMMAND ci_timestamp_chain)
set_tests_properties(ci.timestamp_chain PROPERTIES TIMEOUT 10)

add_executable(ci_signature_work t_signature_work.c)
target_link_libraries(ci_signature_work PRIVATE ci_mbedtls)
target_link_options(ci_signature_work PRIVATE -Wl,--wrap=mbedtls_mpi_exp_mod_unsafe)
target_compile_definitions(ci_signature_work PRIVATE CI_FIXTURES="${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_options(ci_signature_work PRIVATE -Wall -Wno-unused-function)
add_test(NAME ci.signature_work COMMAND ci_signature_work)
set_tests_properties(ci.signature_work PROPERTIES TIMEOUT 60)

add_executable(ci_test_signing t_test_signing.c ${LIBERNT_HOST_SOURCE_ROOT}/sdk/lib/ci/authenticode.c)
target_link_libraries(ci_test_signing PRIVATE ci_mbedtls)
target_link_options(ci_test_signing PRIVATE -Wl,--wrap=mbedtls_mpi_exp_mod_unsafe)
target_compile_definitions(ci_test_signing PRIVATE CI_FIXTURES="${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_options(ci_test_signing PRIVATE -Wall)
add_test(NAME ci.test_signing COMMAND ci_test_signing)
set_tests_properties(ci.test_signing PROPERTIES TIMEOUT 60)

find_package(Python3 REQUIRED COMPONENTS Interpreter)
add_executable(ci_image_catalog t_image_catalog.c ${LIBERNT_HOST_SOURCE_ROOT}/sdk/lib/ci/authenticode.c)
target_link_libraries(ci_image_catalog PRIVATE ci_mbedtls)
target_include_directories(ci_image_catalog PRIVATE ${HOSTWDK_DIR}/include)
target_compile_options(ci_image_catalog PRIVATE -Wall)
add_test(NAME ci.image_catalog COMMAND ci_image_catalog ${Python3_EXECUTABLE} ${LIBERNT_HOST_SOURCE_ROOT}/sdk/lib/ci
         ${CMAKE_CURRENT_SOURCE_DIR}/testsign/unsigned.sys)
set_tests_properties(ci.image_catalog PROPERTIES TIMEOUT 60)
