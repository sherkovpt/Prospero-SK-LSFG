#!/usr/bin/env bash
# v0.10: the tested v0.9 profile (DRS40, HDR auto, LSFG only) plus the in-game overlay menu (GK_MENU) and
# switchable game patches with PS Patch System XML support (GK_GAME_PATCHES).
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
export EXTRA_CFLAGS="-DLPZ_HEADLESS -DLPZ_TIMING_ONLY -DLPZ_PERF_EXTRAS -DLPZ_NO_GUARD -DGK_HDR_AUTO -DGK_FOCUS_PAUSE -DGK_FOCUS_KEEP_LAST -DGK_BOOT3_NO_FINAL_NOTIFY -DGK_EXIT_GUARD -DGK_ONE_SESSION -DGK_LSFG_ONLY -DGK_DRS40 -DGK_MENU -DGK_GAME_PATCHES"
export LPZ_VERSION="${LPZ_VERSION:-gk-lzp-lsfg-v0.10}"
bash "$ROOT/build.sh"
mkdir -p "$ROOT/install/payload"
cp "$ROOT/build/lpz_framegen.elf" "$ROOT/install/payload/gk-lzp-lsfg-v0.10.elf"
sha256sum "$ROOT/install/payload/gk-lzp-lsfg-v0.10.elf"
