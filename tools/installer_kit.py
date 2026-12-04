#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Package the release ROM and its two interactive USB-MIDI launchers."""
from hashlib import sha256
from pathlib import Path
from zipfile import ZIP_DEFLATED, ZipFile

from fm1_install import load_package

root = Path(__file__).resolve().parents[1]
rom = root / "build/vesper/vesper-1.3.fwsc"
product, _ = load_package(str(rom), False)
if product != "FM-1_843":
    raise SystemExit(f"Unexpected firmware identity: {product}")
out = root / "dist/vesper-fm1-installer.zip"
out.parent.mkdir(exist_ok=True)
with ZipFile(out, "w", compression=ZIP_DEFLATED) as kit:
    for source in (rom, root / "docs/INSTALL.md", root / "tools/fm1_install.py",
                   root / "install/Install.command", root / "install/Install.cmd",
                   root / "install/requirements.txt", root / "LICENSE", root / "LICENSING.md"):
        kit.write(source, "vesper-fm1/" + source.name)
    kit.writestr("vesper-fm1/SHA256SUMS", f"{sha256(rom.read_bytes()).hexdigest()}  {rom.name}\n")
    for name in ("assets/Apache-2.0.txt", "assets/fonts/Terminus-LICENSE.txt"):
        kit.write(root / name, "vesper-fm1/" + name)
print(out)
