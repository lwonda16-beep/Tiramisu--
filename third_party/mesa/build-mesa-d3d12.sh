#!/usr/bin/env bash
# tiramisu/third_party/mesa/build-mesa-d3d12.sh — cross-build Mesa 26.3.3
# D3D12 layers (GLOn12 d3d12 Gallium, Dozen dzn Vulkan, spirv_to_dxil) on
# Linux for x86_64 Windows (win64 or uwp) using LLVM 19 clang-cl + lld-link
# + xwin-splatted Windows SDK/CRT.
#
# Output: third_party/mesa/out/<target>/
#   opengl32.dll, libgallium_wgl.dll, vulkan_dzn.dll, dzn_icd.x86_64.json,
#   spirv_to_dxil.dll, libspirv_to_dxil.a, z-1.dll
set -euo pipefail

MESA_VERSION="26.3.3"
MESA_TAG="mesa-${MESA_VERSION}"
MESA_GIT_URL="${MESA_GIT_URL:-https://gitlab.freedesktop.org/mesa/mesa.git}"

HERE="$(cd "$(dirname "$0")" && pwd)"
TARGET="win64"
JOBS="${MESA_JOBS:-4}"
CLEAN=0

for arg in "$@"; do
  case "$arg" in
    --target=win64|--target=uwp) TARGET="${arg#--target=}" ;;
    --jobs=*) JOBS="${arg#--jobs=}" ;;
    --clean) CLEAN=1 ;;
    -h|--help)
      echo "Usage: $0 [--target=win64|uwp] [--jobs=N] [--clean]"
      exit 0
      ;;
    *) echo "Unknown argument: $arg" >&2; exit 2 ;;
  esac
done

LLVM_BIN="${LLVM_BIN:-/usr/lib/llvm-19/bin}"
XWIN_DIR="${UWP_XWIN:-$HOME/.cache/uwp-crossbuild/xwin}"
SRC_DIR="${MESA_SRC_DIR:-$HERE/src/mesa-${MESA_VERSION}}"
WORK_DIR="$HERE/work-${TARGET}"
OUT_DIR="$HERE/out/${TARGET}"
WRAP_DIR="$HERE/work-tools"

for tool in "$LLVM_BIN/clang-cl" "$LLVM_BIN/lld-link" "$LLVM_BIN/llvm-lib" "$LLVM_BIN/llvm-rc"; do
  [[ -x "$tool" ]] || { echo "ERROR: missing LLVM 19 tool: $tool" >&2; exit 2; }
done
for cmd in meson ninja bison flex python3 git; do
  command -v "$cmd" >/dev/null || { echo "ERROR: missing host tool: $cmd" >&2; exit 2; }
done
[[ -f "$XWIN_DIR/sdk/lib/um/x86_64/d3d12.lib" ]] || {
  echo "ERROR: xwin SDK missing at $XWIN_DIR (run xwin --accept-license --arch x86_64 splat --copy --output $XWIN_DIR)" >&2
  exit 2
}

if [[ "$CLEAN" == "1" ]]; then
  rm -rf "$WORK_DIR" "$OUT_DIR"
fi

if [[ ! -d "$SRC_DIR/.git" ]]; then
  mkdir -p "$(dirname "$SRC_DIR")"
  echo "Cloning Mesa ${MESA_TAG} into $SRC_DIR..." >&2
  git clone --depth 1 --branch "$MESA_TAG" "$MESA_GIT_URL" "$SRC_DIR" >&2
fi

mkdir -p "$WRAP_DIR" "$OUT_DIR"

# Wrapper named 'clang-cl' so Meson detects MSVC/clang-cl semantics while:
#  1) Converting Unix absolute file paths (/workspace/...) to relative paths
#     so clang-cl never misparses /w... as the MSVC /w warning flag.
#  2) Supplying xwin -imsvc include dirs (needed by Meson's incdetect.c probe).
cat > "$WRAP_DIR/clang-cl" <<PYEOF
#!/usr/bin/env python3
import os, sys, subprocess
xwin = "${XWIN_DIR}"
args = [
    "${LLVM_BIN}/clang-cl",
    "--target=x86_64-pc-windows-msvc",
    "-fuse-ld=lld",
    "-Wno-unused-command-line-argument",
    f"-imsvc{xwin}/crt/include",
    f"-imsvc{xwin}/sdk/include/ucrt",
    f"-imsvc{xwin}/sdk/include/um",
    f"-imsvc{xwin}/sdk/include/shared",
    f"-imsvc{xwin}/sdk/include/winrt",
    "-DYY_NO_UNISTD_H",
]
cwd = os.getcwd()
for a in sys.argv[1:]:
    if a.startswith(("/workspace/", "/tmp/", "/home/")):
        if os.path.exists(a) or a.endswith((".c", ".cc", ".cpp", ".cxx", ".h", ".hpp", ".obj", ".o", ".lib", ".dll", ".exe", ".def", ".res", ".S", ".s")):
            a = os.path.relpath(a, cwd)
    args.append(a)
sys.exit(subprocess.call(args))
PYEOF
chmod +x "$WRAP_DIR/clang-cl"

cat > "$WRAP_DIR/llvm-rc" <<RCEOF
#!/usr/bin/env bash
exec "${LLVM_BIN}/llvm-rc" \
  "/I${XWIN_DIR}/crt/include" \
  "/I${XWIN_DIR}/sdk/include/um" \
  "/I${XWIN_DIR}/sdk/include/shared" \
  "/I${XWIN_DIR}/sdk/include/ucrt" "$@"
RCEOF
chmod +x "$WRAP_DIR/llvm-rc"

EXTRA_FLAGS="'-Disatty(x)=0'"
if [[ "$TARGET" == "uwp" ]]; then
  EXTRA_FLAGS="'-DWINAPI_FAMILY=WINAPI_FAMILY_APP', '-FI${HERE}/uwp-shims/mesa_uwp_shim.h'"
fi

CROSS_FILE="$WRAP_DIR/cross-${TARGET}.ini"
cat > "$CROSS_FILE" <<INIEOF
[binaries]
c = '${WRAP_DIR}/clang-cl'
cpp = '${WRAP_DIR}/clang-cl'
ar = '${LLVM_BIN}/llvm-lib'
windres = '${WRAP_DIR}/llvm-rc'
c_ld = '${LLVM_BIN}/lld-link'
cpp_ld = '${LLVM_BIN}/lld-link'
pkg-config = 'false'

[built-in options]
c_args = ['-Wno-nonportable-include-path', '-Wno-ignored-pragmas', '-Wno-microsoft-enum-forward-reference', '-D_CRT_SECURE_NO_WARNINGS', ${EXTRA_FLAGS}]
cpp_args = ['-Wno-nonportable-include-path', '-Wno-ignored-pragmas', '-Wno-microsoft-enum-forward-reference', '-D_CRT_SECURE_NO_WARNINGS', ${EXTRA_FLAGS}]
c_link_args = ['/libpath:${XWIN_DIR}/crt/lib/x86_64', '/libpath:${XWIN_DIR}/sdk/lib/ucrt/x86_64', '/libpath:${XWIN_DIR}/sdk/lib/um/x86_64']
cpp_link_args = ['/libpath:${XWIN_DIR}/crt/lib/x86_64', '/libpath:${XWIN_DIR}/sdk/lib/ucrt/x86_64', '/libpath:${XWIN_DIR}/sdk/lib/um/x86_64']

[host_machine]
system = 'windows'
cpu_family = 'x86_64'
cpu = 'x86_64'
endian = 'little'
INIEOF

export PATH="$LLVM_BIN:$PATH"

if [[ ! -f "$WORK_DIR/build.ninja" ]]; then
  meson setup "$WORK_DIR" "$SRC_DIR" \
    --cross-file "$CROSS_FILE" \
    --buildtype=release \
    -Dplatforms=windows \
    -Dgallium-drivers=d3d12 \
    -Dvulkan-drivers=microsoft-experimental \
    -Dspirv-to-dxil=true \
    -Dgallium-d3d12-graphics=enabled \
    -Dgallium-d3d12-video=disabled \
    -Dopengl=true \
    -Dgles1=disabled \
    -Dgles2=enabled \
    -Degl=disabled \
    -Dllvm=disabled \
    -Dzstd=disabled \
    -Dbuild-tests=false \
    -Dwerror=false \
    -Dwrap_mode=default >&2
fi

ninja -C "$WORK_DIR" -j"$JOBS" >&2

for artifact in \
  src/gallium/targets/libgl-gdi/opengl32.dll \
  src/gallium/targets/wgl/libgallium_wgl.dll \
  src/microsoft/vulkan/vulkan_dzn.dll \
  src/microsoft/vulkan/dzn_icd.x86_64.json \
  src/microsoft/spirv_to_dxil/spirv_to_dxil.dll \
  src/microsoft/spirv_to_dxil/libspirv_to_dxil.a \
  subprojects/zlib-1.3.1/z-1.dll; do
  if [[ -f "$WORK_DIR/$artifact" ]]; then
    cp -f "$WORK_DIR/$artifact" "$OUT_DIR/"
  fi
done

echo "$OUT_DIR"
