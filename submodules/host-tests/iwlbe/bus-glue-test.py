#!/usr/bin/env python3
# PROJECT:     LiberNT host-native tests
# LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
# PURPOSE:     The iwlbe register callbacks are reached only through the bus. Every static
#              function a driver file assigns into an IWL_BUS (Write32, Read32, Write8,
#              WritePrph, ReadPrph, GrabNicAccess, ReleaseNicAccess) takes the context the
#              bus carries (Bus->Context), so a direct call with another argument is the page
#              fault of 25a095fc1cb's fix (the bus structure passed for the adapter, a function
#              pointer read as the register base, on the first real device). Such a function may
#              appear only at its definition and at its assignment into a bus. The fake bus of
#              iwlbe.bus checks the context but cannot see a direct call elsewhere in the
#              driver; the VM rows never reach the path. The bus is used through the IwlBus*
#              inlines of iwlboot.h instead.
# COPYRIGHT:   Copyright 2026 The LiberNT contributors
#
# The callbacks cannot be linked into a host test, so drivers/network/dd/iwlbe/*.c are read:
# an assignment `<something>-><field> = <name>;` with one of the seven bus field names names a
# callback; every other occurrence of that identifier in the driver's .c files is a failure.
# A definition is the name opening a line (the tree's style) followed by '('; a forward
# declaration is not expected and would be reported.

import argparse
from pathlib import Path
import re
import sys

parser = argparse.ArgumentParser()
parser.add_argument('--root', type=Path, required=True)
parser.add_argument('--cc', required=True, help='the compiler, unused: kept for the add_test signature')
args = parser.parse_args()
root = args.root.resolve()
driver = root / 'drivers/network/dd/iwlbe'

BUS_FIELDS = ('Write32', 'Read32', 'Write8', 'WritePrph', 'ReadPrph', 'GrabNicAccess', 'ReleaseNicAccess')


def strip_comments(text):
    """Blank the comments, keeping every newline so line numbers stay true."""
    text = re.sub(r'/\*.*?\*/', lambda m: re.sub(r'[^\n]', ' ', m.group()), text, flags=re.S)
    return re.sub(r'//[^\n]*', '', text)


def line_of(text, offset):
    return text.count('\n', 0, offset) + 1


def opens_line(text, offset):
    """True when nothing but whitespace precedes offset on its line."""
    return not re.search(r'\S', text[text.rfind('\n', 0, offset) + 1:offset])


failures, checked = [], []
sources = {path: strip_comments(path.read_text(errors='replace')) for path in sorted(driver.glob('*.c'))}
if not sources:
    print(f'FAIL  no driver sources under {driver.relative_to(root)}')
    sys.exit(1)

# the callbacks: the names assigned into a bus, where each assignment is
assignments = {}   # name -> {(path, line): field}
for path, text in sources.items():
    for match in re.finditer(r'\w+\s*(?:->|\.)\s*(' + '|'.join(BUS_FIELDS) + r')\s*=\s*([A-Za-z_]\w*)\s*;', text):
        assignments.setdefault(match.group(2), {})[(path, line_of(text, match.start(2)))] = match.group(1)

if not assignments:
    print('FAIL  no bus callback assignment found under drivers/network/dd/iwlbe')
    sys.exit(1)

for name in sorted(assignments):
    defined = None
    uses = []
    for path, text in sources.items():
        for match in re.finditer(r'\b' + re.escape(name) + r'\b', text):
            line = line_of(text, match.start())
            if text[match.end():].lstrip().startswith('(') and opens_line(text, match.start()):
                defined = (path, line)          # the definition
            elif (path, line) in assignments[name]:
                continue                        # the assignment into the bus
            else:
                uses.append((path, line))
    where = ', '.join(f'{p.relative_to(root)}:{l} ({assignments[name][(p, l)]})' for p, l in sorted(assignments[name]))
    if defined is None:
        failures.append(f'{name}: assigned into the bus at {where} but no definition found')
    elif uses:
        for path, line in uses:
            failures.append(f'{path.relative_to(root)}:{line}: {name} is called or named directly; a bus callback '
                            f'appears only at its definition and at its assignment into the bus ({where})')
    else:
        checked.append(f'{name} ({where})')

for entry in checked:
    print('ok    ' + entry)
for entry in failures:
    print('FAIL  ' + entry)
print(f'{len(checked)} bus callbacks are reached only through the bus, {len(failures)} direct uses')
sys.exit(1 if failures else 0)
