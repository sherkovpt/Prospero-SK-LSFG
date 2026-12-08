#!/bin/bash
# Compile the gk menu and FPS counter shaders for gfx1030 wave32 with RADV (no GPU: AMD no-op DRM shim), then embed
# them in gk_kernels.h. Run in WSL/Linux from any directory:
#   bash source/mihawk/gk/compile.sh && python3 tools/mk_gk_kernels.py
# Needs glslang (glslang-tools), python3, Mesa's RADV (mesa-vulkan-drivers) and libamdgpu_noop_drm_shim.so
# (mesa-drm-shim). Without root, unpack the .deb files somewhere and set GKTOOL to that root (usr/bin, usr/lib/...).
set -e
cd "$(dirname "$0")"
T=${GKTOOL:-}
LIB=$T/usr/lib/x86_64-linux-gnu
export PATH=$T/usr/bin:$PATH
[ -n "$T" ] && export LD_LIBRARY_PATH=$LIB
export RADV_PERFTEST=cswave32 VK_ICD_FILENAMES=/usr/share/vulkan/icd.d/radeon_icd.json AMDGPU_GPU_ID=NAVI21
SHIM=${AMDGPU_SHIM:-$LIB/libamdgpu_noop_drm_shim.so}
GLSL=$(command -v glslangValidator || command -v glslang)
c() { # name bindings push-bytes
  "$GLSL" -V $1.comp -o $1.spv > /dev/null
  LD_PRELOAD=$SHIM RADV_DEBUG=shaders MESA_SHADER_CACHE_DISABLE=true python3 ../../shaders/radvc.py $1.spv $2 $3 "" > $1.txt 2>&1
  python3 ../../shaders/disasm2bin.py $1.txt $1.bin
  LD_PRELOAD=$SHIM RADVC_CACHE=$1.cache python3 ../../shaders/radvc.py $1.spv $2 $3 "" > /dev/null 2>&1
}
c menu_gk 3,7 0         # storage image + UI buffer, no push constants (the pack's 'menu' layout)
c overlay_gk 3,7 12     # storage image + UI buffer, 3 push dwords (gk_theme.h adds the buffer to the counter passes)
