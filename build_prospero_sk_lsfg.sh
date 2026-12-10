#!/usr/bin/env bash
# Prospero-SK-LSFG: the tested gk-lzp-lsfg v0.9 profile (DRS, HDR auto, LSFG only) plus the in-game overlay menu and
# status bar (GK_MENU), switchable game patches with PS Patch System XML support (GK_GAME_PATCHES) and the character fix
# (GK_CHARFIX: the player from the real frame in generated frames, gk/gk_charfix.h).
# Needs PS5_PAYLOAD_SDK and LLVM_BIN as build.sh does. Writes install/payload/prospero-sk-lsfg.elf.
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
export EXTRA_CFLAGS="-DLPZ_HEADLESS -DLPZ_TIMING_ONLY -DLPZ_PERF_EXTRAS -DLPZ_NO_GUARD -DGK_HDR_AUTO -DGK_FOCUS_PAUSE -DGK_FOCUS_KEEP_LAST -DGK_BOOT3_NO_FINAL_NOTIFY -DGK_EXIT_GUARD -DGK_ONE_SESSION -DGK_LSFG_ONLY -DGK_DRS40 -DGK_MENU -DGK_GAME_PATCHES -DGK_CHARFIX -DGK_SHARP -DGK_POST"
export LPZ_VERSION="${LPZ_VERSION:-v0.1.0}"
bash "$ROOT/build.sh"
mkdir -p "$ROOT/install/payload"
cp "$ROOT/build/lpz_framegen.elf" "$ROOT/install/payload/prospero-sk-lsfg.elf"
sha256sum "$ROOT/install/payload/prospero-sk-lsfg.elf"
