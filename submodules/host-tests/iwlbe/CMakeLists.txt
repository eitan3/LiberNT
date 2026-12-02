# PROJECT:     LiberNT host-native tests
# LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
# PURPOSE:     iwlbe boot builders and register sequences on a fake bus, and the bus glue guard
# COPYRIGHT:   Copyright 2026 The LiberNT contributors

set(IWLBE_DIR ${REACTOS_HOST_SOURCE_ROOT}/drivers/network/dd/iwlbe)

add_executable(iwlbe_bus t_bus.c)
target_include_directories(iwlbe_bus PRIVATE ${IWLBE_DIR})
target_compile_options(iwlbe_bus PRIVATE -Wall -Wextra)
add_test(NAME iwlbe.bus COMMAND iwlbe_bus)

add_executable(iwlbe_ctxt t_ctxt.c)
target_include_directories(iwlbe_ctxt PRIVATE ${IWLBE_DIR})
target_compile_options(iwlbe_ctxt PRIVATE -Wall -Wextra)
add_test(NAME iwlbe.ctxt COMMAND iwlbe_ctxt)

# the interrupt-cause table's reader on a plain table (iwlict.h): a cause and its zero terminator,
# several entries, the saved index, the wrap-around, the all-ones word, the bits against CSR_INT
add_executable(iwlbe_ict t_ict.c)
target_include_directories(iwlbe_ict PRIVATE ${IWLBE_DIR})
target_compile_options(iwlbe_ict PRIVATE -Wall -Wextra)
add_test(NAME iwlbe.ict COMMAND iwlbe_ict)

# the held DISCONNECT_REQUEST: held, completed by the indication, by the watchdog, superseded
add_executable(iwlbe_disc t_disc.c)
target_include_directories(iwlbe_disc PRIVATE ${IWLBE_DIR})
target_compile_options(iwlbe_disc PRIVATE -Wall -Wextra)
add_test(NAME iwlbe.disc COMMAND iwlbe_disc)

# the armed-notification wait: a delivered notification wins over the error that follows it in the
# same worker pass, an error alone is the error, the time alone the timeout
add_executable(iwlbe_wait t_wait.c)
target_include_directories(iwlbe_wait PRIVATE ${IWLBE_DIR})
target_compile_options(iwlbe_wait PRIVATE -Wall -Wextra)
add_test(NAME iwlbe.wait COMMAND iwlbe_wait)

# the parser itself against the image the tree ships (the shim ntddk.h of this directory
# stands in for the kernel header the parser includes)
add_executable(iwlbe_fwparse t_fwparse.c)
target_include_directories(iwlbe_fwparse PRIVATE ${CMAKE_CURRENT_SOURCE_DIR} ${IWLBE_DIR})
target_compile_definitions(iwlbe_fwparse PRIVATE
    IWL_UCODE_IMAGE="${IWLBE_DIR}/fw/iwlwifi-gl-c0-fm-c0-c109.ucode")
target_compile_options(iwlbe_fwparse PRIVATE -Wall -Wextra)
add_test(NAME iwlbe.fwparse COMMAND iwlbe_fwparse)

# the command and notification offsets the driver writes and reads, pinned to the reference
# layouts at the versions the shipped image declares
add_executable(iwlbe_cmds t_cmds.c)
target_include_directories(iwlbe_cmds PRIVATE ${IWLBE_DIR})
target_compile_options(iwlbe_cmds PRIVATE -Wall -Wextra)
add_test(NAME iwlbe.cmds COMMAND iwlbe_cmds)

# the TXPATH_FLUSH command the leave sends for a station and the response it reads (iwlflush.h)
# against the reference's structures at the versions the image declares: the bytes of the command,
# the listed queues with their read pointers, and the replies that give nothing
add_executable(iwlbe_flush t_flush.c)
target_include_directories(iwlbe_flush PRIVATE ${IWLBE_DIR})
target_compile_options(iwlbe_flush PRIVATE -Wall -Wextra)
add_test(NAME iwlbe.flush COMMAND iwlbe_flush)

# the ExtSTA capability's sizes, in windot11.h's order, against vwifi's answer
add_executable(iwlbe_cap t_cap.c)
target_include_directories(iwlbe_cap PRIVATE ${IWLBE_DIR})
target_compile_options(iwlbe_cap PRIVATE -Wall -Wextra)
add_test(NAME iwlbe.cap COMMAND iwlbe_cap)

# the decode of the firmware's UMAC and LMAC error tables (iwlerr.h): the recorded assert of a
# join, the blank tables, the names of fw/img.c's lookup with its CPU nibble, the command word
add_executable(iwlbe_err t_err.c)
target_include_directories(iwlbe_err PRIVATE ${IWLBE_DIR})
target_compile_options(iwlbe_err PRIVATE -Wall -Wextra)
add_test(NAME iwlbe.err COMMAND iwlbe_err)

# the LINK_CONFIG_CMD builder (iwllink.h): every field it writes against the reference's command at
# _VER_9 for a station link without HE: the ADD of the start, the MODIFY of a join before the
# authentication, the beacon timing after it, the deactivation, the edge cases
add_executable(iwlbe_link t_link.c)
target_include_directories(iwlbe_link PRIVATE ${IWLBE_DIR})
target_compile_options(iwlbe_link PRIVATE -Wall -Wextra)
add_test(NAME iwlbe.link COMMAND iwlbe_link)

# the join's commands (iwllink.h, iwlctx.h) against the reference's layouts at the versions the image
# declares, filled as the reference fills them for a station link on channel 48, 20 MHz, without HE:
# every differing byte with its field name, and the payload lines the driver logs
add_executable(iwlbe_join t_join.c)
target_include_directories(iwlbe_join PRIVATE ${IWLBE_DIR})
target_compile_options(iwlbe_join PRIVATE -Wall -Wextra)
add_test(NAME iwlbe.join COMMAND iwlbe_join)

# the RX MPDU descriptor's layout by notification version and the signal from its energies
# (iwlrxmpdu.h): the v3 layout the image declares, v1, S8_MIN and the maximum
add_executable(iwlbe_rxmpdu t_rxmpdu.c)
target_include_directories(iwlbe_rxmpdu PRIVATE ${IWLBE_DIR})
target_compile_options(iwlbe_rxmpdu PRIVATE -Wall -Wextra)
add_test(NAME iwlbe.rxmpdu COMMAND iwlbe_rxmpdu)

# the MSI-X tables' pure logic (iwlmsix.h): the IVAR entry and byte of every cause the reference
# maps, the enabled sets of each phase, the acknowledgement mask, and the translation of the two
# cause registers into CSR_INT's layout, against the reference's numbers
add_executable(iwlbe_msix t_msix.c)
target_include_directories(iwlbe_msix PRIVATE ${IWLBE_DIR})
target_compile_options(iwlbe_msix PRIVATE -Wall -Wextra)
add_test(NAME iwlbe.msix COMMAND iwlbe_msix)

# the transmit security (iwlsec.h): the protection of a data frame, an EAPOL frame and a management
# frame before and after the pairwise key, under the sender's action and the stored privacy exemption
# list; the TX command's bytes against the reference's struct iwl_tx_cmd
add_executable(iwlbe_sec t_sec.c)
target_include_directories(iwlbe_sec PRIVATE ${IWLBE_DIR})
target_compile_options(iwlbe_sec PRIVATE -Wall -Wextra)
add_test(NAME iwlbe.sec COMMAND iwlbe_sec)

# the firmware restart policy (iwlrst.h) without hardware: the restarts admitted in a window, the
# exhaustion, the window that passes
add_executable(iwlbe_rst t_rst.c)
target_include_directories(iwlbe_rst PRIVATE ${IWLBE_DIR})
target_compile_options(iwlbe_rst PRIVATE -Wall -Wextra)
add_test(NAME iwlbe.restart COMMAND iwlbe_rst)

# the driver's register callbacks are reached only through the bus: the fake bus of iwlbe.bus
# checks the context but cannot see a direct call elsewhere in the driver
find_package(Python3 QUIET COMPONENTS Interpreter)
if(Python3_Interpreter_FOUND)
    add_test(NAME iwlbe.bus_glue
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/bus-glue-test.py
            --root ${REACTOS_HOST_SOURCE_ROOT} --cc ${CMAKE_C_COMPILER})
endif()
