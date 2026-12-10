#!/bin/bash
# Compile the sharpening shaders (sharpen.comp, two passes) for gfx1030 wave32 with RADV (no GPU: AMD no-op DRM shim),
# then embed them with: python3 tools/mk_gk_kernels.py sharpen
# Same tools as compile.sh (GKTOOL = the root where the glslang / mesa-drm-shim .deb files were unpacked). Run in WSL:
#   GKTOOL=~/gktool bash source/mihawk/gk/compile_sharpen.sh && python3 tools/mk_gk_kernels.py sharpen
set -e
cd "$(dirname "$0")"
T=${GKTOOL:-}
LIB=$T/usr/lib/x86_64-linux-gnu
export PATH=$T/usr/bin:$PATH
[ -n "$T" ] && export LD_LIBRARY_PATH=$LIB
export RADV_PERFTEST=cswave32 VK_ICD_FILENAMES=/usr/share/vulkan/icd.d/radeon_icd.json AMDGPU_GPU_ID=NAVI21
SHIM=${AMDGPU_SHIM:-$LIB/libamdgpu_noop_drm_shim.so}
GLSL=$(command -v glslangValidator || command -v glslang)
c() { # name pass bindings
  "$GLSL" -V --target-env vulkan1.1 -DPASS=$2 sharpen.comp -o $1.spv > /dev/null || { "$GLSL" -V --target-env vulkan1.1 -DPASS=$2 sharpen.comp -o $1.spv; exit 1; }
  LD_PRELOAD=$SHIM RADV_DEBUG=shaders MESA_SHADER_CACHE_DISABLE=true python3 ../../shaders/radvc.py $1.spv $3 0 "" > $1.txt 2>&1
  python3 ../../shaders/disasm2bin.py $1.txt $1.bin > /dev/null
  LD_PRELOAD=$SHIM RADVC_CACHE=$1.cache python3 ../../shaders/radvc.py $1.spv $3 0 "" > /dev/null 2>&1
  printf "%-10s %6s bytes  scratch=%s  vgprs=%s\n" $1 $(stat -c %s $1.bin) $(grep -c 'scratch_' $1.txt || true) "$(grep -m1 -io 'vgprs: *[0-9]*' $1.txt || true)"
}
c sh_edges 0 3,7,7,7             # the real frame, UI buffer, EDGE, post.comp's UIB
c sh_rcas  1 3,7,7,7             # the real frame, UI buffer, EDGE, post.comp's UIB
