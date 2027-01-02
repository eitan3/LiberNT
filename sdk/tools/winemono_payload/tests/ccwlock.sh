#!/bin/sh
# PROJECT:     LiberNT Wine Mono payload
# LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
# PURPOSE:     Build ccwlock.c with the functions of a cominterop.c and run it
# COPYRIGHT:   Copyright 2026 Eitan Hadar <eitanhadar4@gmail.com>
# Usage: ccwlock.sh <cominterop.c>
set -e
here=$(cd "$(dirname "$0")" && pwd)
out=$(mktemp -d)
trap 'rm -r "${out:?}"' EXIT
body() { awk -v name="$1" 'index($0, name " (") == 1 && !/;/ { p = 1; print "static " type } p { print } /^}/ && p { exit } { type = $0; sub(/^static /, "", type) }' "$2"; }
{
	awk '/^typedef struct \{/ { t = "" ; p = 1 } p { t = t $0 "\n" } /^} MonoCCW;/ { print t; exit } /^}/ { p = 0 }' "$1"
	echo 'typedef struct { gpointer vtable; MonoCCW *ccw; } MonoCCWInterface;'
} > "$out/ccwlock-types.h"
{
	body cominterop_ccw_addref_impl "$1"
	body cominterop_ccw_release_impl "$1"
	body cominterop_get_ccw_gchandle "$1"
	body cominterop_get_ccw_handle "$1"
	body cominterop_get_ccw_object "$1"
	echo 'static MonoObjectHandle query_target (MonoCCWInterface *ccwe) { MonoCCW *ccw = ccwe->ccw;'
	awk '/^cominterop_ccw_queryinterface_impl \(.*[^;]$/ { p = 1 } p && /MonoObjectHandle object = / { print; exit }' "$1"
	echo 'return object; }'
	echo 'static MonoObject *invoke_target (MonoCCWInterface *ccwe) {'
	awk '/^cominterop_ccw_invoke_impl \(/ { p = 1 } p && /MonoObject\* object = / { print; exit }' "$1"
	echo 'return object; }'
	echo 'static MonoCCW *find_ccw (MonoObjectHandle object) {'
	awk '/^cominterop_get_ccw_checked \(.*[^;]$/ { p = 1; next } p && /itf == mono_class_get_iunknown_class/ { exit } p == 2 { print } p && /^{/ { p = 2 }' "$1" \
		| grep -v 'MonoClass\* iface\|MonoCustomAttrInfo'
	echo 'return ccw; }'
} > "$out/ccwlock-functions.h"
"${CC:-clang}" -w -I"$out" -o "$out/ccwlock" "$here/ccwlock.c"
"$out/ccwlock"
