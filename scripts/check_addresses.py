#!/usr/bin/env python3
"""Every file names the project's repository and site as src/addresses/addresses.h does.
Left out: what tells of the past (docs/releases, a released package's files), and links that were shared before.
Usage: check_addresses.py"""
import pathlib
import re
import subprocess
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
OWNER = "src/addresses/addresses.h"
PAST = ("docs/releases/", "src/ship/package/tests/released_")
BEFORE = "a link from before the move"  # beside a link that has to be read for ever
NAMED = re.compile(r"https?://(?:github\.com/[\w.-]+|[\w-]+\.github\.io)/GstPipeStudio\b"
                   r"|github\.repository == '[\w.-]+/GstPipeStudio'")


def main():
    text = (ROOT / OWNER).read_text(encoding="utf-8")
    repository, site = (re.search(rf'{name} =\s*"([^"]+)"', text)[1].rstrip("/") for name in ("kRepository", "kSite"))
    right = {repository, site, f"github.repository == '{repository.removeprefix('https://github.com/')}'"}
    wrong = []
    files = subprocess.run(["git", "ls-files"], cwd=ROOT, text=True, capture_output=True, check=True).stdout.splitlines()
    for file in files:
        if file.startswith(PAST) or not (ROOT / file).is_file():
            continue
        try:
            lines = (ROOT / file).read_text(encoding="utf-8").splitlines()
        except UnicodeDecodeError:
            continue  # a picture
        wrong += [f"{file}:{n}: {found}" for n, line in enumerate(lines, 1) if BEFORE not in line
                  for found in NAMED.findall(line) if found not in right]
    print("\n".join(wrong + [f"{len(files)} files, {len(wrong)} other addresses than {OWNER} has"]))
    return 1 if wrong else 0


if __name__ == "__main__":
    sys.exit(main())
