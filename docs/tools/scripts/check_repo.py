#!/usr/bin/env python3
"""Checks the repository rules that need neither a compiler nor the game. CI runs it on every push and PR.

    python docs/tools/scripts/check_repo.py

- every key of a plugin's config.cpp is in its shipped ini, and the other way round, once;
- every key has a row in the plugin's option table, and the page that row links to exists;
- the symbol CSVs are well formed: columns, confidence, source, status, addresses, bytes, unique ids;
- the localisation CSVs have no line the game's reader would misread (it shifts every text after one);
- no game binary, decompilation or machine-local file is tracked.

Prints one line per problem and exits non-zero if there is any.
"""
import csv
import re
import subprocess
import sys
from collections import Counter
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]

# config.cpp, shipped ini, page with the option table
PLUGINS = [
    ("patch/src/config.cpp", "patch/mod/performance_patch/performance_patch.ini", "docs/README.md"),
    ("script_extender/src/config.cpp", "script_extender/mod/script_extender/script_extender.ini",
     "script_extender/README.md"),
]

LOCALISATION = "script_extender"

SYMBOLS = "docs/re/symbols"
COLUMNS = {
    "functions.csv": ["va", "name", "conf", "area", "src", "note"],
    "globals.csv": ["va", "name", "kind", "conf", "src", "note"],
    "structs.csv": ["struct", "offset", "name", "type", "conf", "src", "note"],
    "patch_sites.csv": ["id", "va", "original", "patched", "status", "src", "note"],
}
ALLOWED = {
    "conf": {"C", "I", "?"},
    "src": {"cp", "re"},
    "status": {"proposal", "experimental", "built", "confirmed", "shipped", "documented", "diagnostic", "unsafe"},
}
VA = re.compile(r"0x[0-9A-F]{8}")
BYTES = re.compile(r"([0-9A-F]{2}( [0-9A-F]{2})*)?")

FORBIDDEN = re.compile(r"^docs/re/decomp/|\.local\.cmd$|\.(exe|dll|pdb|gpr)$", re.IGNORECASE)

problems = []


def problem(where, text):
    problems.append(f"{where}: {text}")


def read(path):
    return (ROOT / path).read_text(encoding="utf-8-sig")


def check_options(config, ini, page):
    code_keys = re.findall(r'^\s*\{"(\w+)",', read(config), re.MULTILINE)
    ini_keys = re.findall(r"^\s*(\w+)\s*=", read(ini), re.MULTILINE)
    if not code_keys:
        problem(config, "no ini keys found: has the kKeys table changed shape?")
    for path, keys in ((config, code_keys), (ini, ini_keys)):
        for key, count in Counter(keys).items():
            if count > 1:
                problem(path, f"{key} appears {count} times")
    for key in sorted(set(code_keys) - set(ini_keys)):
        problem(ini, f"{key} is missing (it is in {config})")
    for key in sorted(set(ini_keys) - set(code_keys)):
        problem(config, f"{key} is missing (it is in {ini})")

    documented = set()
    for row in re.findall(r"^\|([^|]*)\|", read(page), re.MULTILINE):
        documented.update(re.findall(r"`(\w+)`", row))
        for link in re.findall(r"\]\(([^)#]+)", row):
            if not (ROOT / page).parent.joinpath(link).is_file():
                problem(page, f"links to {link}, which does not exist")
    for key in sorted(set(code_keys) - documented):
        problem(page, f"no table row for {key}")


def check_csv(name, columns):
    path = f"{SYMBOLS}/{name}"
    with open(ROOT / path, encoding="utf-8", newline="") as file:
        reader = csv.reader(file)
        if next(reader, None) != columns:
            problem(path, f"the header is not {','.join(columns)}")
            return
        ids = set()
        for row in reader:
            where = f"{path}:{reader.line_num}"
            if len(row) != len(columns):
                problem(where, f"{len(row)} columns instead of {len(columns)} (quote notes that contain a comma)")
                continue
            cell = dict(zip(columns, row))
            for column, allowed in ALLOWED.items():
                if column in cell and cell[column] not in allowed:
                    problem(where, f"{column} is '{cell[column]}', not one of {' '.join(sorted(allowed))}")
            if "va" in cell and not VA.fullmatch(cell["va"]):
                problem(where, f"va '{cell['va']}' is not like 0x0072ECF0")
            if "original" in cell and not BYTES.fullmatch(cell["original"]):
                problem(where, f"original '{cell['original']}' is not like E8 01 11")
            if "id" in cell:
                if cell["id"] in ids:
                    problem(where, f"id {cell['id']} is used twice")
                ids.add(cell["id"])


def check_localisation():
    """The game reads all keys into one list and all texts into another and pairs them by position. A line without
    a ';' (a blank one too) breaks the pairing for the rest of the files, the mod's included."""
    for file in sorted((ROOT / LOCALISATION).glob("**/localisation/*.csv")):
        data = file.read_bytes()
        path = file.relative_to(ROOT).as_posix()
        if not data.endswith(b"\n"):
            problem(path, "the last line has no line end")
        for number, line in enumerate(data.removesuffix(b"\n").split(b"\n"), 1):
            if b";" not in line:
                problem(f"{path}:{number}", "no ';' (blank line?): the game would shift every text after it")


def check_tracked_files():
    files = subprocess.run(["git", "ls-files", "-z"], cwd=ROOT, check=True, capture_output=True).stdout
    for path in files.decode("utf-8").split("\0"):
        if FORBIDDEN.search(path):
            problem(path, "must not be in the repository")


def main():
    for plugin in PLUGINS:
        check_options(*plugin)
    for name, columns in COLUMNS.items():
        check_csv(name, columns)
    check_localisation()
    check_tracked_files()
    for line in problems:
        print(line)
    print(f"check_repo: {len(problems)} problem(s)" if problems else "check_repo: OK")
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main())
