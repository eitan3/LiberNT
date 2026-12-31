/*
 * PROJECT:     LiberNT API tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Calls a method of a COM object by its number in the function table
 * COPYRIGHT:   Copyright 2027 LiberNT
 */

#pragma once

#define METHOD(Object, Slot, ...) ((HRESULT (STDMETHODCALLTYPE *)(__VA_ARGS__))(*(void ***)(Object))[Slot])
#define ARGUMENT(Value) ((ULONG_PTR)(Value))

#define CALL0(Object, Slot) METHOD(Object, Slot, void *)(Object)
#define CALL1(Object, Slot, A) METHOD(Object, Slot, void *, ULONG_PTR)(Object, ARGUMENT(A))
#define CALL2(Object, Slot, A, B) \
    METHOD(Object, Slot, void *, ULONG_PTR, ULONG_PTR)(Object, ARGUMENT(A), ARGUMENT(B))
#define CALL3(Object, Slot, A, B, C) \
    METHOD(Object, Slot, void *, ULONG_PTR, ULONG_PTR, ULONG_PTR)(Object, ARGUMENT(A), ARGUMENT(B), ARGUMENT(C))
#define CALL4(Object, Slot, A, B, C, D) \
    METHOD(Object, Slot, void *, ULONG_PTR, ULONG_PTR, ULONG_PTR, ULONG_PTR) \
        (Object, ARGUMENT(A), ARGUMENT(B), ARGUMENT(C), ARGUMENT(D))
#define CALL5(Object, Slot, A, B, C, D, E) \
    METHOD(Object, Slot, void *, ULONG_PTR, ULONG_PTR, ULONG_PTR, ULONG_PTR, ULONG_PTR) \
        (Object, ARGUMENT(A), ARGUMENT(B), ARGUMENT(C), ARGUMENT(D), ARGUMENT(E))
#define PICK_CALL(Object, A, B, C, D, E, Call, ...) Call

/* Stands for a call with up to five integers or pointers, because 32-bit methods take no variable arguments */
#define CALL(Object, Slot, ...) \
    PICK_CALL(Object, ##__VA_ARGS__, CALL5, CALL4, CALL3, CALL2, CALL1, CALL0, 0)(Object, Slot, ##__VA_ARGS__)
