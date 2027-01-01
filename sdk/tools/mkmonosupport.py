#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Ahmed ARIF <arif.ing@outlook.com>

import argparse
import os
import shutil
import subprocess
import sys
import tempfile


def read_table(directory, name):
    path = os.path.join(directory, name + ".idt")
    if not os.path.exists(path):
        return []
    with open(path, encoding="cp1252") as handle:
        lines = handle.read().splitlines()
    header = lines[0].split("\t")
    rows = []
    for line in lines[3:]:
        if not line:
            continue
        values = line.split("\t")
        values += [""] * (len(header) - len(values))
        rows.append(dict(zip(header, values)))
    return rows


def long_name(name):
    return name.split("|")[-1]


def directory_path(directories, key):
    parts = []
    while key and key != "TARGETDIR":
        entry = directories[key]
        default = long_name(entry["DefaultDir"].split(":")[0])
        if key == "WindowsFolder":
            break
        if default != ".":
            parts.append(default)
        key = entry["Directory_Parent"]
    if key != "WindowsFolder":
        raise SystemExit("unsupported directory root for " + key)
    return "\\".join(reversed(parts))


SUPPORT_PACKAGE = "winemono-support.msi"
REDIRECTED_CLASSES = ("clsid", "directshow", "interface", "media type", "mediafoundation")


def wow64_key(key):
    parts = key.split("\\")
    if parts[0].lower() != "software":
        return key
    if len(parts) > 1 and parts[1].lower() == "classes":
        if len(parts) > 2 and parts[2].lower() in REDIRECTED_CLASSES:
            return "\\".join(parts[:2] + ["Wow6432Node"] + parts[2:])
        return key
    return "\\".join([parts[0], "WOW6432Node"] + parts[1:])


def inf_quote(text):
    return '"' + text.replace('"', '""') + '"'


def registry_line(key, name, value, component_dir, file_paths):
    if name in ("*", "+"):
        if value:
            raise SystemExit("key marker with a value under " + key)
        return 'HKLM,%s,,0x00000010' % inf_quote(key)
    if name == "-":
        raise SystemExit("unsupported registry delete marker under " + key)
    value = value.replace("[$" + component_dir[0] + "]", component_dir[1])
    for file_key, file_path in file_paths.items():
        value = value.replace("[#" + file_key + "]", file_path)
    if "[" in value:
        raise SystemExit("unsupported formatted value %s under %s" % (value, key))
    if value.startswith("##"):
        return 'HKLM,%s,%s,0x00000000,%s' % (inf_quote(key), inf_quote(name), inf_quote(value[1:]))
    if value.startswith("#%"):
        return 'HKLM,%s,%s,0x00020000,%s' % (inf_quote(key), inf_quote(name), inf_quote(value[2:]))
    if value.startswith("#x"):
        raise SystemExit("unsupported binary value under " + key)
    if value.startswith("#"):
        return 'HKLM,%s,%s,0x00010001,%d' % (inf_quote(key), inf_quote(name), int(value[1:]))
    return 'HKLM,%s,%s,0x00000000,%s' % (inf_quote(key), inf_quote(name), inf_quote(value))


def extracted_files(files_dir):
    files = {}
    for root, _, names in os.walk(files_dir):
        for name in names:
            full = os.path.join(root, name)
            parts = os.path.relpath(full, files_dir).split(os.sep)
            files["\\".join(long_name(part.split(":")[0]) for part in parts).lower()] = full
    return files


def find_extracted(files, relative):
    matches = [full for path, full in files.items() if ("\\" + path).endswith("\\" + relative.lower())]
    if len(matches) != 1:
        raise SystemExit("extracted file not found: " + relative)
    return matches[0]


def unpack(msi, is64, system_root, files_dir):
    """Return the image files and the registry lines that installing the package would leave behind."""
    work = tempfile.mkdtemp(prefix="monosupport-")
    try:
        subprocess.run(["msidump", "-d", work, msi], check=True, stdout=subprocess.DEVNULL)
        shutil.rmtree(files_dir, ignore_errors=True)
        os.makedirs(files_dir)
        subprocess.run(["msiextract", "-C", files_dir, msi], check=True, stdout=subprocess.DEVNULL)
        directories = {row["Directory"]: row for row in read_table(work, "Directory")}
        components = {row["Component"]: row for row in read_table(work, "Component")}
        file_rows = read_table(work, "File")
        link_rows = read_table(work, "Symlinks")
        registry_rows = read_table(work, "Registry")
    finally:
        shutil.rmtree(work, ignore_errors=True)

    def installed(component):
        condition = components[component]["Condition"]
        if not condition:
            return True
        if condition in ("VersionNT64", "(VersionNT64)"):
            return is64
        raise SystemExit("unsupported component condition " + condition)

    extracted = extracted_files(files_dir)
    entries = {}
    file_paths = {}
    for row in file_rows:
        component = row["Component_"]
        if not installed(component):
            continue
        relative = directory_path(directories, components[component]["Directory_"]) + "\\" + long_name(row["FileName"])
        entries[relative] = find_extracted(extracted, relative)
        file_paths[row["File"]] = system_root + "\\" + relative

    for row in link_rows:
        link = directory_path(directories, row["Directory"]) + "\\" + row["Basename"]
        target = directory_path(directories, row["TargetDirectory"]) + "\\" + row["TargetBasename"]
        if target not in entries:
            raise SystemExit("link %s names a file that is not installed: %s" % (link, target))
        entries[link] = entries[target]

    lines = []
    for row in registry_rows:
        component = row["Component_"]
        if not installed(component):
            continue
        attributes = int(components[component]["Attributes"] or "0")
        if row["Root"] == "0":
            key = "Software\\Classes\\" + row["Key"]
        elif row["Root"] == "2":
            key = row["Key"]
        else:
            raise SystemExit("unsupported registry root " + row["Root"])
        if is64 and not attributes & 0x100:
            key = wow64_key(key)
        target = "%s\\%s\\" % (system_root, directory_path(directories, components[component]["Directory_"]))
        lines.append(registry_line(key, row["Name"], row["Value"], (component, target), file_paths))
    return entries, lines


def main():
    parser = argparse.ArgumentParser(description="Preinstall the contents of a Wine Mono package")
    parser.add_argument("msi", help="the runtime package, or its support package alone")
    parser.add_argument("arch")
    parser.add_argument("system_root")
    parser.add_argument("out_dir")
    args = parser.parse_args()

    for tool in ("msidump", "msiextract"):
        if not shutil.which(tool):
            raise SystemExit(tool + " (msitools) is required to preinstall Wine Mono")

    is64 = args.arch != "i386"
    entries, lines = unpack(args.msi, is64, args.system_root, os.path.join(args.out_dir, "files"))
    support = [source for path, source in entries.items() if path.lower().endswith("\\" + SUPPORT_PACKAGE)]
    if support:
        support_entries, support_lines = unpack(support[0], is64, args.system_root,
                                                os.path.join(args.out_dir, "support"))
        entries.update(support_entries)
        lines += support_lines

    with open(os.path.join(args.out_dir, "monosupport.inf"), "w", encoding="ascii", newline="\r\n") as handle:
        handle.write("\n".join(["[Version]", 'Signature = "$Windows NT$"', "", "[AddReg]"] + lines) + "\n")
    with open(os.path.join(args.out_dir, "monosupport.lst"), "w", encoding="utf-8") as handle:
        for path, source in entries.items():
            handle.write("%s=%s\n" % (path.replace("\\", "/"), source))
    return 0


if __name__ == "__main__":
    sys.exit(main())
