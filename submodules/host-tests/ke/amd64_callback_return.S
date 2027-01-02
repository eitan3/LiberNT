/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     The kernel's own KiCallbackReturn, assembled for the host
 * COPYRIGHT:   Copyright 2027 LiberNT
 */

#define MACRO(...) .macro __VA_ARGS__
#define ENDM .endm

.macro .PROC name
    \name:
.endm
.macro .ENDPROLOG
.endm
.macro .ENDP
.endm
.macro PUBLIC symbol
    .global \symbol
.endm

.intel_syntax noprefix
#include "amd64_callback_return.h"
#include "amd64_restore_exception_state.inc"

.text
#include "amd64_callback_return.inc"

.section .note.GNU-stack, "", @progbits
