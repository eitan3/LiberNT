#!/bin/sh
# PROJECT:     LiberNT Wine Mono payload
# LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
# PURPOSE:     Build typetable.c with the hash functions of a Mono source tree and run it
# COPYRIGHT:   Copyright 2026 Eitan Hadar <eitanhadar4@gmail.com>
# Usage: typetable.sh <mono/metadata directory>
set -e
here=$(cd "$(dirname "$0")" && pwd)
out=$(mktemp -d)
trap 'rm -r "${out:?}"' EXIT
body() { awk -v name="$1" 'index($0, name " (") && !/;/ && (index($0, name) == 1 || /^static int/) { p = 1; if (index($0, name) == 1) print "static " type } p { print } /^}/ && p { exit } { type = $0; sub(/^static /, "", type) }' "$2"; }
{
	body mono_metadata_str_hash "$1/metadata.c"
	body mono_metadata_type_hash "$1/metadata.c"
	body memory_manager_type_hash "$1/memory-manager.c"
	body mono_g_hash_table_find_slot "$1/mono-hash.c"
	echo "#define TABLE_HASH $(sed -n 's/.*type_hash = mono_g_hash_table_new_type_internal ((GHashFunc)\([a-z_]*\),.*/\1/p' "$1/memory-manager.c")"
} > "$out/typetable-functions.h"
"${CC:-clang}" -w -I"$out" -o "$out/typetable" "$here/typetable.c"
"$out/typetable"
