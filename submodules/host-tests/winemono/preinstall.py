#!/usr/bin/env python3
# PROJECT:     LiberNT host-native tests
# LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
# PURPOSE:     Files and registry entries of a Wine Mono package that the disk image preinstalls
# COPYRIGHT:   Copyright 2027 LiberNT

import json
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile

FAKE_TOOL = """#!{python}
import json, os, sys
package = json.load(open(sys.argv[3]))
if os.path.basename(sys.argv[0]) == "msidump":
    for name, rows in package["tables"].items():
        with open(os.path.join(sys.argv[2], name + ".idt"), "w") as out:
            out.write("\\n".join(["\\t".join(row) for row in [rows[0], ["s72"], [name]] + rows[1:]]) + "\\n")
else:
    for name, data in package["files"].items():
        path = os.path.join(sys.argv[2], name)
        os.makedirs(os.path.dirname(path), exist_ok=True)
        open(path, "w").write(json.dumps(data) if isinstance(data, dict) else data)
"""

DIRECTORY = ["Directory", "Directory_Parent", "DefaultDir"]
COMPONENT = ["Component", "Directory_", "Attributes", "Condition"]
FILE = ["File", "Component_", "FileName"]
REGISTRY = ["Registry", "Root", "Key", "Name", "Value", "Component_"]

SUPPORT = {
    "tables": {
        "Directory": [DIRECTORY, ["TARGETDIR", "", "SourceDir"], ["WindowsFolder", "TARGETDIR", "."],
                      ["net", "WindowsFolder", "Microsoft.NET"], ["fw", "net", "Framework"],
                      ["fw64", "net", "Framework64"]],
        "Component": [COMPONENT, ["reg", "fw", "4", ""], ["reg64", "fw64", "260", "(VersionNT64)"]],
        "File": [FILE, ["csc", "reg", "csc.exe"], ["csc64", "reg64", "csc.exe"]],
        "Registry": [REGISTRY, ["a", "2", "Software\\Microsoft\\.NETFramework", "InstallRoot", "[$reg]", "reg"],
                     ["b", "2", "Software\\Microsoft\\.NETFramework", "InstallRoot", "[$reg64]", "reg64"],
                     ["c", "2", "Software\\Microsoft\\NDP", "Install", "#1", "reg"]],
    },
    "files": {"Microsoft.NET/Framework/csc.exe": "32", "Microsoft.NET/Framework64/csc.exe": "64"},
}

RUNTIME = {
    "tables": {
        "Directory": [DIRECTORY, ["TARGETDIR", "", "SourceDir"], ["WindowsFolder", "TARGETDIR", "."],
                      ["base", "WindowsFolder", "mono:."], ["mono", "base", "mono-2.0:."],
                      ["lib", "mono", "lib"], ["libmono", "lib", "mono"], ["45", "libmono", "4.5"],
                      ["gac", "libmono", "gac"], ["sys", "gac", "SYSTEM~1|System.Windows"],
                      ["support", "mono", "support"], ["tlbdir", "WindowsFolder", "Microsoft.NET"]],
        "Component": [COMPONENT, ["c45", "45", "0", ""], ["csys", "sys", "0", ""], ["csup", "support", "0", ""],
                      ["ctlb", "tlbdir", "0", ""], ["ctlb64", "tlbdir", "0", "VersionNT64"]],
        "File": [FILE, ["corlib", "c45", "mscorlib.dll"], ["syswin", "csys", "SYSTEM~1.DLL|System.Windows.dll"],
                 ["sup", "csup", "winemono-support.msi"], ["lib\\mscorlib.tlb", "ctlb", "mscorlib.tlb"],
                 ["tlb64", "ctlb64", "mscorlib64.tlb"]],
        "Symlinks": [["Filename", "Basename", "Directory", "TargetBasename", "TargetDirectory"],
                     ["l", "System.Windows.dll", "45", "System.Windows.dll", "sys"]],
        "Registry": [REGISTRY, ["t", "0", "TypeLib\\{1}\\2.4\\0\\win32", "", "[#lib\\mscorlib.tlb]", "ctlb"],
                     ["u", "0", "TypeLib\\{1}\\2.4\\0\\win64", "", "[#tlb64]", "ctlb64"]],
    },
    "files": {"mono:./mono-2.0:./lib/mono/4.5/mscorlib.dll": "corlib",
              "mono:./mono-2.0:./lib/mono/gac/System.Windows/System.Windows.dll": "syswin",
              "mono:./mono-2.0:./support/winemono-support.msi": SUPPORT,
              "Microsoft.NET/mscorlib.tlb": "tlb", "Microsoft.NET/mscorlib64.tlb": "tlb64"},
}


def preinstall(tool, work, arch, package):
    out = work / arch
    out.mkdir()
    msi = work / (arch + ".msi")
    msi.write_text(json.dumps(package))
    environment = dict(os.environ, PATH=str(work / "bin") + os.pathsep + os.environ["PATH"])
    result = subprocess.run([sys.executable, "-B", tool, msi, arch, "C:\\Windows", out], env=environment,
                            capture_output=True, text=True)
    if result.returncode:
        return result.stderr, None
    entries = dict(line.split("=", 1) for line in (out / "monosupport.lst").read_text().splitlines())
    files = {name: Path(source).read_text() for name, source in entries.items()}
    lines = (out / "monosupport.inf").read_bytes().decode("ascii").split("\r\n")
    return files, lines[4:-1]


def main():
    root = Path(sys.argv[1])
    tool = root / "sdk/tools/mkmonosupport.py"
    failures = []

    def check(condition, text):
        if not condition:
            failures.append(text)

    with tempfile.TemporaryDirectory() as directory:
        work = Path(directory)
        (work / "bin").mkdir()
        for name in ("msidump", "msiextract"):
            path = work / "bin" / name
            path.write_text(FAKE_TOOL.format(python=sys.executable))
            path.chmod(0o755)

        files, lines = preinstall(tool, work, "amd64", RUNTIME)
        if lines is None:
            sys.exit("amd64: " + files)
        runtime = "mono/mono-2.0/lib/mono/"
        common = {runtime + "4.5/mscorlib.dll": "corlib", runtime + "4.5/System.Windows.dll": "syswin",
                  runtime + "gac/System.Windows/System.Windows.dll": "syswin",
                  "Microsoft.NET/mscorlib.tlb": "tlb", "Microsoft.NET/Framework/csc.exe": "32"}
        files.pop("mono/mono-2.0/support/winemono-support.msi", None)
        check(files == dict(common, **{"Microsoft.NET/mscorlib64.tlb": "tlb64",
                                       "Microsoft.NET/Framework64/csc.exe": "64"}), "amd64 files: %r" % files)
        typelib = 'HKLM,"Software\\Classes\\TypeLib\\{1}\\2.4\\0\\win%s","",0x00000000,"C:\\Windows\\Microsoft.NET\\%s"'
        framework = 'HKLM,"Software\\%sMicrosoft\\.NETFramework","InstallRoot",0x00000000,"C:\\Windows\\Microsoft.NET\\%s\\"'
        ndp = 'HKLM,"Software\\%sMicrosoft\\NDP","Install",0x00010001,1'
        expected = [typelib % ("32", "mscorlib.tlb"), typelib % ("64", "mscorlib64.tlb"),
                    framework % ("WOW6432Node\\", "Framework"), framework % ("", "Framework64"), ndp % "WOW6432Node\\"]
        check(lines == expected, "amd64 registry: %r" % lines)

        inf = (root / "base/setup/libernt/oobeapps.inf").read_text(encoding="utf-8")
        for section in ("WineMono.x86", "WineMono.arm64"):
            detect = re.search(r"^\[%s\]$.*?^Detect = \"%%10%%\\([^\"]+)\"$" % re.escape(section), inf, re.M | re.S)
            check(detect and detect.group(1).replace("\\", "/") in files,
                  section + ": Finish Setup does not detect the preinstalled runtime")

        files, lines = preinstall(tool, work, "i386", RUNTIME)
        if lines is None:
            sys.exit("i386: " + files)
        files.pop("mono/mono-2.0/support/winemono-support.msi", None)
        check(files == common, "i386 files: %r" % files)
        check(lines == [typelib % ("32", "mscorlib.tlb"), framework % ("", "Framework"), ndp % ""],
              "i386 registry: %r" % lines)

        broken = dict(RUNTIME, tables=dict(RUNTIME["tables"]))
        broken["tables"]["Symlinks"] = [RUNTIME["tables"]["Symlinks"][0], ["l", "a.dll", "45", "missing.dll", "sys"]]
        message, lines = preinstall(tool, work, "arm64", broken)
        check(lines is None and "missing.dll" in message, "a link to a missing file was accepted")

    for failure in failures:
        print(failure)
    print("%d failures" % len(failures))
    return bool(failures)


if __name__ == "__main__":
    sys.exit(main())
