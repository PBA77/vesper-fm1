#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Run the instrument, filter and scene checks with a native C compiler.
set -eu
cd "$(dirname "$0")/.."
out=build/host
mkdir -p "$out"
python3 vesper/tables.py "$out/vesper_tables.h"
set -- -O2 -fwrapv -DDINGHY_HOST -DFM1_POOL= -Ifirmware/hal -Ifirmware/src -Ifirmware/gen "-I$out"
"${CC:-cc}" "$@" vesper/app.c -o "$out/vesper"
"${CC:-cc}" "$@" tests/scene_controls.c -o "$out/scene_controls"
"${CC:-cc}" -O2 "-I$out" tests/master_filter_test.c -lm -o "$out/master_filter_test"
"$out/scene_controls"
"$out/master_filter_test"
python3 tests/patch_decay.py "$out/vesper"
