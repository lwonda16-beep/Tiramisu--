#!/usr/bin/env bash
# tiramisu/tools/engine-replay.sh
# Build and run the synthetic engine replay guest PE harnesses offline on Linux.
#
# Usage:
#   tools/engine-replay.sh [--reuse-libtrt] [--filter <name>] [--json <path>] [--verbose]
#
# Exit 0 = all harnesses completed with 0 unexpected FAILs (xFAILs are tracked
# as known gaps with issue references).
set -euo pipefail
here="$(cd "$(dirname "$0")/.." && pwd)"
cd "$here"

REUSE_LIBTRT=0
PASS_ARGS=()
while [[ $# -gt 0 ]]; do
  case "$1" in
    --reuse-libtrt) REUSE_LIBTRT=1; shift ;;
    --filter|--json) PASS_ARGS+=("$1" "$2"); shift 2 ;;
    --verbose) PASS_ARGS+=("$1"); shift ;;
    *) echo "Unknown arg: $1" >&2; exit 2 ;;
  esac
done

LLVM_BIN="/usr/lib/llvm-19/bin"
CLANG="$LLVM_BIN/clang"
[[ -x "$CLANG" ]] || CLANG="$(command -v clang-19 || command -v clang)"
LLD_LINK="$HOME/.local/bin/lld-link"
[[ -x "$LLD_LINK" ]] || LLD_LINK="$(command -v lld-link-19 || command -v lld-link)"
CXX="$(command -v clang++-19 || command -v clang++)"

out="tests/out"
rdir="$out/engine_replay"
ldir="$rdir/libs"
mkdir -p "$rdir" "$ldir"

if [[ "$REUSE_LIBTRT" == "0" || ! -f "$out/libtrt.a" ]]; then
  if [[ ! -f "$out/libtrt.a" ]]; then
    objdir="$out/trt_objs"
    mkdir -p "$objdir"
    printf "%s\n" src/trt/*.cpp | xargs -P"${TRT_JOBS:-2}" -I{} bash -c '
      f="$1"; base="$(basename "$f" .cpp)"
      clang++ -std=c++20 -O2 -Wall -Wextra -Werror -fno-pie -Ithird_party/mono/usr/include/mono-2.0 -c "$f" -o "'"$objdir"'/${base}.o"
    ' _ {}
    "$CLANG" -O2 -Wall -fno-pie -c src/host/vendor/miniz_tinfl.c -o "$objdir/miniz_tinfl.o"
    "$CLANG" -std=gnu11 -O2 -fno-pie -c src/trt/mojo_hlsl.c -o "$objdir/mojo_hlsl.o"
    "$CLANG" -O2 -Wall -fno-pie -c src/trt/vendor_stb_vorbis.c -o "$objdir/vendor_stb_vorbis.o" -DSTB_VORBIS_NO_STDIO
    "$CLANG" -O2 -Wall -fno-pie -c src/trt/vendor_dr_mp3.c -o "$objdir/vendor_dr_mp3.o"
    ar rcs "$out/libtrt.a" "$objdir"/*.o
  fi
fi

# 1. Build x64 import libraries for replay guests
for def in tests/engine_replay/defs/*.def; do
  name="$(basename "$def" .def)"
  "$LLD_LINK" /lib /def:"$def" /out:"$ldir/${name}.lib" /machine:x64 /noentry >/dev/null
done

# Build x86-32 import libraries for the PE32 Cocos2d-x guest
for base in replay_kernel32 replay_user32 replay_opengl32 replay_fmod; do
  "$LLD_LINK" /lib /def:"tests/engine_replay/defs/${base}.def" \
    /out:"$ldir/${base}_x86.lib" /machine:x86 /noentry >/dev/null
done

# 2. Cross-compile PE64 replay guests
build_pe64() {
  local src="$1" exe="$2"; shift 2
  local obj="$rdir/$(basename "$src" .c).obj"
  "$CLANG" --target=x86_64-pc-windows-msvc -O2 -ffreestanding -fno-builtin \
    -Wall -Wextra -c "$src" -o "$obj"
  "$LLD_LINK" "$obj" "$@" /NODEFAULTLIB /ENTRY:guest_main /SUBSYSTEM:WINDOWS \
    /MACHINE:X64 /DYNAMICBASE /OUT:"$rdir/$exe" >/dev/null
}

build_pe64 tests/engine_replay/guest_replay_unity.c guest_replay_unity.exe \
  "$ldir/replay_kernel32.lib" "$ldir/replay_user32.lib" "$ldir/replay_d3d11.lib" \
  "$ldir/replay_xinput.lib" "$ldir/replay_fmod.lib"

build_pe64 tests/engine_replay/guest_replay_unreal.c guest_replay_unreal.exe \
  "$ldir/replay_kernel32.lib" "$ldir/replay_dxgi.lib" "$ldir/replay_d3d11.lib" \
  "$ldir/replay_d3dcompiler.lib"

build_pe64 tests/engine_replay/guest_replay_godot3.c guest_replay_godot3.exe \
  "$ldir/replay_kernel32.lib" "$ldir/replay_user32.lib" "$ldir/replay_gdi32.lib" \
  "$ldir/replay_opengl32.lib"

build_pe64 tests/engine_replay/guest_replay_godot4.c guest_replay_godot4.exe \
  "$ldir/replay_kernel32.lib" "$ldir/replay_vulkan1.lib" "$ldir/replay_d3d12.lib" \
  "$ldir/replay_ole32.lib"

build_pe64 tests/engine_replay/guest_replay_gamemaker.c guest_replay_gamemaker.exe \
  "$ldir/replay_kernel32.lib" "$ldir/replay_user32.lib" "$ldir/replay_d3d11.lib" \
  "$ldir/replay_xaudio2.lib" "$ldir/replay_xinput.lib" "$ldir/replay_winmm.lib"

build_pe64 tests/engine_replay/guest_replay_fna.c guest_replay_fna.exe \
  "$ldir/replay_kernel32.lib" "$ldir/replay_user32.lib" "$ldir/replay_ole32.lib" \
  "$ldir/replay_d3d11.lib" "$ldir/replay_dxgi.lib" "$ldir/replay_xaudio2.lib" \
  "$ldir/replay_xinput.lib"

build_pe64 tests/engine_replay/guest_replay_steamworks.c guest_replay_steamworks.exe \
  "$ldir/replay_kernel32.lib" "$ldir/replay_steam.lib"

build_pe64 tests/engine_replay/guest_replay_middleware.c guest_replay_middleware.exe \
  "$ldir/replay_kernel32.lib" "$ldir/replay_mfplat.lib" "$ldir/replay_openal32.lib" \
  "$ldir/replay_ole32.lib"

# 3. Cross-compile PE32 Cocos2d-x guest
"$CLANG" --target=i686-pc-windows-msvc -O2 -ffreestanding -fno-builtin \
  -Wall -Wextra -c tests/engine_replay/guest_replay_cocos2dx32.c \
  -o "$rdir/guest_replay_cocos2dx32.obj"
"$LLD_LINK" "$rdir/guest_replay_cocos2dx32.obj" \
  "$ldir/replay_kernel32_x86.lib" "$ldir/replay_user32_x86.lib" \
  "$ldir/replay_opengl32_x86.lib" "$ldir/replay_fmod_x86.lib" \
  /NODEFAULTLIB /ENTRY:guest32_main /SUBSYSTEM:WINDOWS /MACHINE:X86 \
  /BASE:0x10000000 /OUT:"$rdir/guest_replay_cocos2dx32.exe" >/dev/null

# 4. Build host runner
"$CXX" -std=c++20 -O2 -Wall -Wextra -no-pie \
  tests/engine_replay/test_engine_replay.cpp "$out/libtrt.a" -lpthread \
  -o "$rdir/test_engine_replay"

# 5. Execute runner (with optional external hook)
if [[ -n "${TRT_REPLAY_HOOK:-}" ]]; then
  exec "$TRT_REPLAY_HOOK" "$rdir/test_engine_replay" --bin-dir "$rdir" "${PASS_ARGS[@]}"
else
  exec "$rdir/test_engine_replay" --bin-dir "$rdir" "${PASS_ARGS[@]}"
fi
