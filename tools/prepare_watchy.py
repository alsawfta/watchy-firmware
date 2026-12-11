# SPDX-License-Identifier: GPL-3.0-only
"""Prepare the pinned Watchy library in .deps/ for Arduino CLI."""

import argparse
import hashlib
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import urllib.request
import zipfile


ROOT = Path(__file__).resolve().parents[1]
URL = "https://downloads.arduino.cc/libraries/github.com/sqfmi/Watchy-1.4.15.zip"
SHA256 = "3a70604397669499ef07f9a2f06b07c7445cdf50a4c83faa256622ff0d1dc812"
PATCH = ROOT / "patches" / "watchy-1.4.15.patch"


def contents(directory):
    return {p.relative_to(directory): hashlib.sha256(p.read_bytes()).digest()
            for p in directory.rglob("*") if p.is_file()}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--archive", type=Path, help="Use a local Watchy-1.4.15.zip")
    args = parser.parse_args()
    deps = ROOT / ".deps"
    deps.mkdir(exist_ok=True)
    destination = deps / "Watchy"
    with tempfile.TemporaryDirectory(dir=deps) as work:
        work = Path(work)
        archive = args.archive
        if archive is None:
            archive = work / "upstream.zip"
            with urllib.request.urlopen(URL, timeout=60) as response, archive.open("wb") as out:
                shutil.copyfileobj(response, out)
        if hashlib.sha256(archive.read_bytes()).hexdigest() != SHA256:
            raise SystemExit("Watchy archive checksum mismatch. Use the Arduino Library Manager release.")

        staged = work / "Watchy"
        staged.mkdir()
        with zipfile.ZipFile(archive) as upstream:
            for member in upstream.infolist():
                name = member.filename.removeprefix("Watchy-1.4.15/")
                if member.is_dir() or not (name.startswith("src/") or name in ("LICENSE", "library.properties")):
                    continue
                target = staged / name
                target.parent.mkdir(parents=True, exist_ok=True)
                target.write_bytes(upstream.read(member))
        # Apply paths relative to the staged library, even inside a Git checkout.
        env = dict(os.environ, GIT_CEILING_DIRECTORIES=str(work))
        subprocess.run(["git", "apply", "--whitespace=nowarn", str(PATCH)], cwd=staged, env=env, check=True)
        if destination.exists():
            if contents(destination) != contents(staged):
                raise SystemExit("Existing .deps/Watchy differs. Move it aside, then rerun setup.")
        else:
            staged.rename(destination)
    print("Watchy 1.4.15 is ready in .deps/Watchy")


if __name__ == "__main__":
    main()
