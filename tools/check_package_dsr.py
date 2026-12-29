# SPDX-License-Identifier: GPL-3.0-or-later
# Checks the Remastered edition's finished zip (package_release_dsr.bat runs it):
#   python -I tools/check_package_dsr.py <zip>
# Exit 0: nothing found. Exit 1: every finding on a line of its own.
#
#   * the zip holds the files it should and no other;
#   * the programs have src/version.h's version, and the launcher sets the variable that the DLL asks for;
#   * the shipped INI has the co-op started by the launcher (PrepareToCoop = launcher), no password and the co-op's own save;
#   * nothing personal is in any file: this PC's user name, a path of a user's folder or of another drive,
#     a Steam id (the names come from the PC that builds, so none is written here).
import os
import re
import sys
import zipfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
LAUNCHER = "PrepareToCoop-DSR.exe"
PROGRAMS = ["dinput8.dll", LAUNCHER, "PTC-Achievements.exe"]
INI = "DSR-Coop-FPS-Unlock.ini"
FILES = PROGRAMS + [INI, "README.md", "NOTICE.md", "LICENSE.txt", "FPS-Unlock-LICENSE.txt", "FPS-Unlock-README.md",
                    "dearxan-LICENSE-MIT.txt", "dearxan-LICENSE-APACHE.txt", "dearxan-THIRD-PARTY.txt",
                    "SafetyHook-LICENSE.txt", "Zydis-LICENSE.txt", "Zycore-LICENSE.txt"]
SETTINGS = {"PrepareToCoop": "launcher", "Password": "", "SaveFileExtension": "ptc", "FreePlay": "false"}
# Not of this PC: dearxan's and Rust's own build machines, in the panic messages of the library, and the names under which the
# game knows its own files.
OTHERS_PATHS = [r"C:\Users\runneradmin", "N:\\FRPG\\"]

found = []


def finding(text):
    found.append(text)


def strings(data):
    """Every run of 5 or more printable characters, one byte or two bytes each."""
    for m in re.finditer(rb"[\x20-\x7e]{5,}", data):
        yield m.group().decode("ascii")
    for m in re.finditer(rb"(?:[\x20-\x7e]\x00){5,}", data):
        yield m.group().decode("utf-16-le")


def personal(name, texts):
    names = {os.environ.get("USERNAME", ""), os.path.basename(os.path.expanduser("~"))}
    names = [n for n in names if len(n) >= 3]
    for s in texts:
        for n in names:
            if re.search(r"(?<![A-Za-z0-9])" + re.escape(n) + r"(?![A-Za-z0-9])", s, re.I):
                finding(f"{name}: a name of this PC: {s[:120]!r}")
        for m in re.finditer(r"(?<![A-Za-z])[A-Za-z]:[\\/](?:Users[\\/][A-Za-z0-9._-]+|[A-Za-z0-9._ -]+[\\/])", s):
            if not any(m.group().lower().startswith(o.lower()) for o in OTHERS_PATHS):
                finding(f"{name}: a path: {s[:160]!r}")
        if re.search(r"(?<!\d)7656119\d{10}(?!\d)", s):
            finding(f"{name}: a Steam id: {s[:120]!r}")


def main():
    if len(sys.argv) != 2:
        print("usage: check_package_dsr.py <zip>")
        return 1
    with open(os.path.join(ROOT, "src", "version.h"), encoding="utf-8") as f:
        version = re.search(r'PREPARE_TO_COOP_VERSION "([0-9.]+)"', f.read()).group(1)
    if os.path.basename(sys.argv[1]) != f"Prepare-to-Coop-v{version}-REMASTERED.zip":
        finding(f"the zip's name is not Prepare-to-Coop-v{version}-REMASTERED.zip")
    with zipfile.ZipFile(sys.argv[1]) as z:
        held = {i.filename: z.read(i) for i in z.infolist()}
    for name in sorted(set(FILES) - set(held)):
        finding(f"missing: {name}")
    for name in sorted(set(held) - set(FILES)):
        finding(f"not one of the package's files: {name}")
    if not found:
        for name in PROGRAMS:
            if version.encode("utf-16-le") not in held[name]:
                finding(f"{name}: version {version} is not in its resources")
        for name in (LAUNCHER, "dinput8.dll"):
            if "PTC_COOP".encode("utf-16-le") not in held[name]:
                finding(f"{name}: the variable PTC_COOP is not in it")
        ini = held[INI].decode("utf-8")
        for key, want in SETTINGS.items():
            values = re.findall(r"^%s[ \t]*=[ \t]*([^\r\n#;]*?)[ \t\r]*(?:[#;].*)?$" % key, ini, re.M)
            if values != [want]:
                finding(f"{INI}: {key} is {values}, not {want!r}")
        for name, data in held.items():
            personal(name, list(strings(data)) if name in PROGRAMS else data.decode("utf-8", "replace").splitlines())
    for f in found:
        print("  " + f)
    print(f"check_package_dsr: version {version}, {len(held)} files, {len(found)} finding(s)")
    return 1 if found else 0


sys.exit(main())
