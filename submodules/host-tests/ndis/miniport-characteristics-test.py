#!/usr/bin/env python3
# PROJECT:     LiberNT host-native tests
# LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
# PURPOSE:     Every in-tree NDIS 6 miniport must register with the characteristics header
#              revision Windows requires for the NDIS version it declares (the rule
#              drivers/network/ndis/ndis/60driver.c enforces): revision 2 from NDIS 6.1,
#              revision 3 from 6.80 (6.89 takes 2 again). NDIS_STATUS_BAD_CHARACTERISTICS
#              is 0xC0010005, which reads like STATUS_ACCESS_VIOLATION in a boot log.
# COPYRIGHT:   Copyright 2026 The LiberNT contributors
#
# The drivers cannot be linked into a host test, so their DriverEntry sources are read:
# for each NdisMRegisterMiniportDriver() call the fourth argument names the characteristics
# variable, whose Header.Revision, Header.Size and NDIS version assignments are resolved
# in the same file; the NDIS version macros come from the driver's own -DNDISxxx_MINIPORT
# in its CMakeLists.txt (sdk/include/ddk/ndis.h maps them the same way).

import argparse
from pathlib import Path
import re
import sys

parser = argparse.ArgumentParser()
parser.add_argument('--root', type=Path, required=True)
parser.add_argument('--cc', required=True, help='the compiler, unused: kept for the add_test signature')
args = parser.parse_args()
root = args.root.resolve()

# sdk/include/ddk/ndis.h: NDIS_MINIPORT_MAJOR_VERSION / NDIS_MINIPORT_MINOR_VERSION
NDIS_DEFINES = {
    'NDIS50_MINIPORT': (5, 0), 'NDIS51_MINIPORT': (5, 1), 'NDIS60_MINIPORT': (6, 0),
    'NDIS61_MINIPORT': (6, 1), 'NDIS620_MINIPORT': (6, 20), 'NDIS630_MINIPORT': (6, 30),
    'NDIS640_MINIPORT': (6, 40), 'NDIS650_MINIPORT': (6, 50), 'NDIS651_MINIPORT': (6, 51),
    'NDIS660_MINIPORT': (6, 60), 'NDIS670_MINIPORT': (6, 70), 'NDIS680_MINIPORT': (6, 80),
    'NDIS681_MINIPORT': (6, 81), 'NDIS682_MINIPORT': (6, 82), 'NDIS683_MINIPORT': (6, 83),
    'NDIS684_MINIPORT': (6, 84), 'NDIS685_MINIPORT': (6, 85), 'NDIS686_MINIPORT': (6, 86),
    'NDIS687_MINIPORT': (6, 87), 'NDIS688_MINIPORT': (6, 88), 'NDIS689_MINIPORT': (6, 89),
}
SUPPORTED_MINORS = {0, 1, 20, 30, 40, 50, 51, 60, 70, 80, 81, 82, 83, 84, 85, 86, 87, 88, 89}


def required_revision(major, minor):
    """60driver.c Ndis6ValidateMiniportDriverCharacteristics."""
    if major != 6:
        return 1
    if minor >= 80 and minor != 89:
        return 3
    if minor >= 1:
        return 2
    return 1


def ndis_version_of(path):
    """The NDIS version the driver's build defines, from the nearest CMakeLists.txt with a -DNDIS..._MINIPORT."""
    for directory in path.parents:
        cmake = directory / 'CMakeLists.txt'
        if cmake.is_file():
            text = cmake.read_text(errors='replace')
            found = re.findall(r'-D(NDIS\d+_MINIPORT)\b', text)
            if found:
                return NDIS_DEFINES[found[0]], found[0]
            if directory == root:
                break
    return None, None


def fourth_argument(source, call_start):
    """The fourth comma-separated argument of the call that starts at call_start ('(' index)."""
    depth, args, current = 0, [], []
    i = call_start
    while i < len(source):
        c = source[i]
        if c == '(':
            depth += 1
            if depth > 1:
                current.append(c)
        elif c == ')':
            depth -= 1
            if depth == 0:
                args.append(''.join(current))
                break
            current.append(c)
        elif c == ',' and depth == 1:
            args.append(''.join(current))
            current = []
        else:
            current.append(c)
        i += 1
    return [a.strip() for a in args]


def assignment(source, variable, field, before=None):
    """The last `<variable>.<field> = ...;` before the call at `before` (a name may be reused for
    a timer or an interrupt characteristics structure earlier in the file)."""
    last = None
    for match in re.finditer(re.escape(variable) + r'\s*\.\s*' + re.escape(field) + r'\s*=\s*([^;]+);', source):
        if before is not None and match.start() > before:
            break
        last = match
    return last.group(1).strip() if last else None


def strip_comments(text):
    """Blank the comments, keeping every newline so line numbers stay true."""
    text = re.sub(r'/\*.*?\*/', lambda m: re.sub(r'[^\n]', ' ', m.group()), text, flags=re.S)
    return re.sub(r'//[^\n]*', '', text)


def resolve(expr, version_define):
    """-> (kind, value): ('rev', n) | ('size', n) | ('sizeof', None) | ('version', (major, minor)) | None."""
    if expr is None:
        return None
    expr = re.sub(r'\s+', ' ', expr)
    m = re.fullmatch(r'NDIS_MINIPORT_DRIVER_CHARACTERISTICS_REVISION_(\d+)', expr)
    if m:
        return ('rev', int(m.group(1)))
    m = re.fullmatch(r'NDIS_SIZEOF_MINIPORT_DRIVER_CHARACTERISTICS_REVISION_(\d+)', expr)
    if m:
        return ('size', int(m.group(1)))
    if re.fullmatch(r'sizeof\s*\(.*\)', expr):
        return ('sizeof', None)
    if version_define is None:
        return None
    major, minor = version_define[0] if isinstance(version_define, tuple) else NDIS_DEFINES[version_define]
    if expr == 'NDIS_MINIPORT_MAJOR_VERSION':
        return ('literal', major)
    if expr == 'NDIS_MINIPORT_MINOR_VERSION':
        return ('literal', minor)
    m = re.fullmatch(r'(0x[0-9a-fA]+|\d+)', expr)
    if m:
        return ('literal', int(m.group(1), 0))
    return None


def split_lines_for(text, offset):
    return text.count('\n', 0, offset) + 1


failures, checked = [], []
for source in sorted(root.glob('drivers/**/*.c')):
    if 'drivers/network/ndis/' in str(source.relative_to(root)):
        continue
    text = strip_comments(source.read_text(errors='replace'))
    if 'NdisMRegisterMiniportDriver(' not in text:
        continue
    version_define_pair = ndis_version_of(source)
    for call in re.finditer(r'NdisMRegisterMiniportDriver\s*\(', text):
        arguments = fourth_argument(text, call.end() - 1)
        if len(arguments) < 4:
            continue
        name = arguments[3].lstrip('&').strip()
        line = split_lines_for(text, call.start())
        relative = source.relative_to(root)
        if not re.fullmatch(r'[A-Za-z_]\w*', name):
            failures.append(f'{relative}:{line}: cannot name the characteristics variable ({arguments[3]})')
            continue
        revision = resolve(assignment(text, name, 'Header.Revision', call.start()), version_define_pair)
        size = resolve(assignment(text, name, 'Header.Size', call.start()), version_define_pair)
        major = resolve(assignment(text, name, 'MajorNdisVersion', call.start()), version_define_pair)
        minor = resolve(assignment(text, name, 'MinorNdisVersion', call.start()), version_define_pair)
        if None in (revision, size, major, minor):
            failures.append(f'{relative}:{line}: {name}: unresolved ' + ', '.join(
                f'{field}={assignment(text, name, field, call.start())}' for field, value in
                (('Header.Revision', revision), ('Header.Size', size), ('MajorNdisVersion', major), ('MinorNdisVersion', minor))
                if value is None))
            continue
        if major[0] != 'literal' or minor[0] != 'literal':
            failures.append(f'{relative}:{line}: {name}: NDIS version is not a literal or macro')
            continue
        version = (major[1], minor[1])
        needed = required_revision(*version)
        problems = []
        if version[0] == 6 and version[1] not in SUPPORTED_MINORS:
            problems.append(f'NDIS {version[0]}.{version[1]:02d} is not a supported minor version')
        if revision[0] != 'rev':
            problems.append(f'Header.Revision is {assignment(text, name, "Header.Revision", call.start())}, not a NDIS_MINIPORT_DRIVER_CHARACTERISTICS_REVISION_n')
        elif revision[1] < needed:
            problems.append(f'Header.Revision {revision[1]} < revision {needed} required for NDIS {version[0]}.{version[1]:02d}')
        if size[0] == 'size' and revision[0] == 'rev' and size[1] != revision[1]:
            problems.append(f'Header.Size names revision {size[1]} while Header.Revision is {revision[1]}')
        if size[0] == 'size' and size[1] < needed:
            problems.append(f'Header.Size names revision {size[1]} < revision {needed}')
        entry = f'{relative}:{line}: {name}: NDIS {version[0]}.{version[1]:02d}, header revision {revision[1] if revision[0] == "rev" else "?"}'
        if problems:
            failures.append(entry + ' -- ' + '; '.join(problems))
        else:
            checked.append(entry)

for entry in checked:
    print('ok    ' + entry)
for entry in failures:
    print('FAIL  ' + entry)
print(f'{len(checked)} miniports register with the header revision their NDIS version requires, {len(failures)} do not')
sys.exit(1 if failures else 0)
