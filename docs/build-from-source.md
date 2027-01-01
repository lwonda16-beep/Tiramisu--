# Building Tiramisu on Linux

This guide is for contributors who want to build the project from source on a
Linux host. It covers the external tools that are **not** vendored in this
repository, where each script looks for them, and the order to run the builds.

The gate builds and runs entirely from the committed tree. The first
`build-host.sh` also downloads the Mono 6.8 source tarball once (about 243 MB,
pinned SHA-256) unless it is already cached. These builds prove that the guest
PEs, loader, bridges, and host link correctly; they do **not** prove console
behaviour: on-console gameplay can only be verified on a real Xbox in Dev Mode.

## Pipeline

```text
third_party/build-fna-stack.sh   managed XNA/FNA stack + native bridges
        |
tools/build-test.sh              offline gate (the only valid gate)
        |
tools/build-host.sh              UWP host cross-build + app layout
        |
tools/pack.sh / tools/release.sh package + sign (MSIX)
```

`tools/build-host.sh` runs the offline gate first unless `SKIP_GATE=1`.
`tools/release.sh` calls `build-host.sh` once and then packs both release
flavours.

## Prerequisites

| Component | Used by | Notes |
|---|---|---|
| Bash, coreutils, `git` | all scripts | `sha256sum`, `stat`, `find`; `git` clones/updates this repo. The FNA/FNA3D/FAudio sources are committed, so the managed stack needs no network. |
| `curl`, `tar`/`xz`, `patch`, `make` | `third_party/build-fna-stack.sh`, Mono-for-UWP | `make` only reads the FNA Makefile for its exact `mcs` command; `curl`/`tar`/`patch` fetch and prepare the pinned Mono tarball. |
| `file`, `binutils` (`objdump`, `strings`) | `tools/build-test.sh`, `tools/build-host.sh` | PE/ELF checks; a minimal image without binutils fails even when the compiler is present. |
| CMake + a host C/C++ compiler | `third_party/build-fna-stack.sh` | Builds FNA3D and FAudio. `build-essential` and `cmake` cover the C/C++ side. |
| SDL2 development files | FNA3D, FAudio | `libsdl2-dev` on Debian/Ubuntu. The scripts build with `-DBUILD_SDL3=OFF`. |
| Vulkan headers + Lavapipe | gate graphics suite (`tests/test_d3d.cpp`) | `libvulkan-dev` + `mesa-vulkan-drivers` on Debian/Ubuntu. The test compiles against `<vulkan/vulkan.h>`, `dlopen`s `libvulkan.so.1`, and needs a CPU Vulkan device for the FSR 3.1 shader suite. |
| LLVM 19 | `tools/build-test.sh`, `tools/build-host.sh`, Mono-for-UWP | Needs `clang`, `clang++`, `clang-cl`, `lld-link`, `llvm-dlltool`, `llvm-lib`, and `llvm-nm`. |
| `uwp-crossbuild` wrapper | `tools/build-host.sh`, Mono-for-UWP | External wrapper; see below. |
| xwin Windows SDK splat | `tools/build-host.sh`, gate graphics suite | Cached at `~/.cache/uwp-crossbuild/xwin`. |
| Mono 6.8 + classic `mcs` | `third_party/build-fna-stack.sh`, gate Mono suites, host packaging | `mono`, `mcs`, `monodis`, and the Mono 4.5 framework assemblies. |
| `makemsix` | `tools/build-host.sh` (PATH check), `tools/pack.sh` | Must support `pack` and `unpack -ac`. |
| `osslsigncode` + `openssl` | `tools/pack.sh` | Certificate generation, signing, and signature verification. |
| Python 3 + Pillow | `tools/pack.sh` | Pillow is used by `tools/gen-assets.py` for the branding assets. |
| `xvfb-run` (optional) | gate Celeste suite | Only needed when the optional Celeste fixture is present. |

### 1. Base packages (Debian/Ubuntu)

```sh
sudo apt install -y \
  build-essential cmake curl file git libvulkan-dev mesa-vulkan-drivers \
  openssl patch python3 python3-pil xz-utils libsdl2-dev osslsigncode
```

`tools/build-test.sh` uses `file` and `python3` directly; the host checks use
`objdump`, `strings`, and `stat`, and `tools/pack.sh` uses `openssl`. A minimal
image without `file`/binutils/coreutils/`openssl` will fail even when the
compiler is present.

### 2. LLVM 19

The gate hard-codes `/usr/lib/llvm-19/bin/clang` and
`/usr/lib/llvm-19/bin/llvm-dlltool`, falling back to
`$HOME/.local/bin/clang-19` for the compiler. It also invokes `clang++` and
`llvm-nm` from `PATH`, and looks for `lld-link` at
`$HOME/.local/bin/lld-link`.

Install LLVM 19 from your distribution (or the official LLVM 19 packages), then
make the expected names visible:

```sh
sudo apt install -y clang-19 lld-19 llvm-19

mkdir -p "$HOME/.local/bin"
ln -sf /usr/lib/llvm-19/bin/clang "$HOME/.local/bin/clang-19"
ln -sf /usr/lib/llvm-19/bin/lld-link "$HOME/.local/bin/lld-link"
ln -sf /usr/lib/llvm-19/bin/llvm-nm  "$HOME/.local/bin/llvm-nm"
export PATH="$HOME/.local/bin:/usr/lib/llvm-19/bin:$PATH"

clang --version   # must report 19.x
clang++ --version
lld-link --version
llvm-nm --version
```

If `clang-19` is only available under a versioned name, add
`/usr/lib/llvm-19/bin` to `PATH` (as above) instead of symlinking every tool.

### 3. `uwp-crossbuild` wrapper

`tools/build-host.sh` compiles the UWP host through the external
`uwp-crossbuild` wrapper. It is **not** part of this repository. The script
looks for it in this order:

1. `$UWP_CROSSBUILD`
2. `../gow-uwp/ref/uwp-crossbuild` (sibling of the repository root)
3. `$HOME/gow-uwp/ref/uwp-crossbuild`

The selected directory must contain an executable `scripts/build.sh`:

```sh
export UWP_CROSSBUILD=/path/to/uwp-crossbuild
test -x "$UWP_CROSSBUILD/scripts/build.sh"
```

If it is missing, `build-host.sh` exits with
`ERROR: uwp-crossbuild wrapper not found (set UWP_CROSSBUILD)`.

### 4. xwin Windows SDK cache

The UWP host and the optional graphics bridge suite need the Windows SDK and
UCRT headers from an xwin splat. `xwin` is an external tool (Rust crate or
prebuilt binary); install it, then create the cache at the fixed path the
scripts expect:

```sh
xwin --accept-license --arch x86_64 splat --output "$HOME/.cache/uwp-crossbuild/xwin"
test -d "$HOME/.cache/uwp-crossbuild/xwin/sdk"
```

This accepts Microsoft's SDK licence. The cache is a local build artifact and
is not committed. Without it, `build-host.sh` exits with the `xwin` command
above; the gate's graphics bridge suite is skipped instead.

### 5. Mono 6.8 + `mcs`

The managed stack is built with the classic Mono compiler, not the .NET SDK.
The tested/referenced version is **Mono 6.8.0.105** (the version shipped by
Ubuntu 24.04 packages). `mcs` and `monodis` are checked by
`third_party/fna/build-fna.sh`; the gate's Mono suites skip visibly when they
are absent.

```sh
sudo apt install -y mono-devel mono-utils

mono --version     # expect 6.8.0.105 on Ubuntu 24.04
mcs --version      # provided by mono-mcs, pulled in by mono-devel
monodis --version  # provided by mono-utils
```

Requirements:

- `/usr/lib/mono/4.5/mscorlib.dll` and the `System*` framework assemblies
  must exist. `tools/build-host.sh` copies them with `cp -rL` (dereferenced)
  into the app layout and asserts that `mscorlib`, `System`, `System.Core`,
  and `System.Xml` are real files. Override the source root with
  `MONO_FRAMEWORK_DIR` if your distribution uses a different prefix.
- The gate uses the vendored 6.8 headers and `libmono-2.0.so.1` under
  `third_party/mono/usr/`; those are committed and need no system package.
- The UWP Mono runtime is rebuilt from the official
  `mono-6.8.0.105.tar.xz` tarball on first use. It is downloaded to
  `~/.cache/tiramisu/mono-uwp` and verified against a pinned SHA-256, so the
  first `build-host.sh` needs network access (about 243 MB).

Do not replace `mcs`/`monodis` with `dotnet`, `csc`, or a .NET SDK toolchain:
the FNA build extracts its exact `mcs` command line from the upstream
Makefile.

### 6. `makemsix` and `osslsigncode`

`tools/build-host.sh` checks for `makemsix` on `PATH` up front (before it
runs the gate), and `tools/pack.sh` uses it for `makemsix pack` plus a
round-trip `makemsix unpack -ac`. Install a `makemsix` build that supports both
commands and put it on `PATH`:

```sh
command -v makemsix
makemsix
```

`osslsigncode` comes from the base packages above:

```sh
osslsigncode -v
```

### 7. Python 3 + Pillow

The offline gate only needs Python 3 for its generator/check scripts, but
`tools/pack.sh` regenerates the UWP assets with Pillow:

```sh
python3 -c 'import PIL; print(PIL.__version__)'
```

## Verify the prerequisites

```sh
python3 -c 'import PIL; print("Pillow", PIL.__version__)'
mono --version | head -1
mcs --version | head -1
monodis --version | head -1
clang --version | head -1
lld-link --version
llvm-nm --version | head -1
UWP_CB="${UWP_CROSSBUILD:-$PWD/../gow-uwp/ref/uwp-crossbuild}"
[[ -x "$UWP_CB/scripts/build.sh" ]] || UWP_CB="$HOME/gow-uwp/ref/uwp-crossbuild"
test -x "$UWP_CB/scripts/build.sh" && echo "uwp-crossbuild: OK"
test -d "$HOME/.cache/uwp-crossbuild/xwin/sdk" && echo "xwin SDK: OK"
test -f /usr/include/vulkan/vulkan.h && echo "Vulkan headers: OK"
ls /usr/share/vulkan/icd.d/*lvp*.json >/dev/null 2>&1 && echo "Lavapipe ICD: OK"
test -f "${MONO_FRAMEWORK_DIR:-/usr/lib/mono}/4.5/mscorlib.dll" \
  && echo "Mono framework: OK"
command -v makemsix osslsigncode >/dev/null && echo "packaging tools: OK"
```

## Build

```sh
# 1. Managed XNA/FNA stack + native bridges (idempotent; add --force to rebuild)
TRT_JOBS=1 third_party/build-fna-stack.sh

# 2. Offline gate: the only valid gate. build-test-cached.sh is stale.
TRT_JOBS=1 tools/build-test.sh

# 3. UWP host cross-build (runs the gate first unless SKIP_GATE=1)
TRT_JOBS=1 tools/build-host.sh

# 4. Package + sign. release.sh builds the host once and emits both flavours.
tools/pack.sh out
# or:
tools/release.sh
```

The host build writes `out/layout/tiramisu.exe`, the Mono framework
(`mono/4.5` + `mono/gac`), the Mono config, and the FNA assemblies under
`out/layout/`. `tools/pack.sh` adds the manifest, branding assets, and
`tests/out/guest_hello.exe`, so run the gate (or `build-host.sh`, which runs
it) before packing.

Useful environment variables:

| Variable | Meaning |
|---|---|
| `TRT_JOBS` | Compile parallelism (default 4 for the gate precompile, 2 for the UWP host). |
| `UWP_CROSSBUILD` | Path to the external `uwp-crossbuild` wrapper. |
| `MONO_FRAMEWORK_DIR` | Mono framework root for host packaging (default `/usr/lib/mono`). |
| `SKIP_GATE=1` | Skip the gate inside `build-host.sh` after a separate green gate. |
| `SKIP_MONO_CELESTE=1` | Skip the optional offline Celeste regression. |
| `SKIP_PRECOMPILE=1` | Reuse an existing `tests/out/libtrt.a`. |
| `MONO_UWP_REBUILD=1` | Force a rebuild of the cached UWP Mono runtime. |

### Optional Mono/Celeste suites

The gate deliberately skips two managed tests when their inputs are missing:

- Celeste requires `$HOME/celeste-xbox/Celeste/Celeste.exe` and the FMOD banks
  at `$HOME/celeste-xbox/Celeste/Content/FMOD/Desktop`, plus `xvfb-run`.
- The FNA platform probe requires `mcs` and the vendored
  `third_party/mono/usr/lib/libmono-2.0.so.1`.

A skip is printed with its reason; it is not a pass. If you change the managed
path, install the fixtures and re-run so those suites actually execute.

## Failure triage

| Message | Cause |
|---|---|
| `ERROR: clang 19 not found` | LLVM 19 is not installed or `clang-19` is not at `/usr/lib/llvm-19/bin` / `~/.local/bin`. |
| `ERROR: uwp-crossbuild wrapper not found` | Set `UWP_CROSSBUILD`, or place the wrapper at `../gow-uwp/ref/uwp-crossbuild` / `$HOME/gow-uwp/ref/uwp-crossbuild`. |
| `ERROR: no SDK — run: xwin ...` | Create the xwin splat at `~/.cache/uwp-crossbuild/xwin`. |
| `ERROR: makemsix not in PATH` | Install `makemsix` and add it to `PATH`. |
| `fatal error: 'vulkan/vulkan.h' file not found` | Install `libvulkan-dev` (the graphics suite compiles `tests/test_d3d.cpp`). |
| `FAIL: vkCreateInstance failed` / `Lavapipe ... not found` | Install `mesa-vulkan-drivers` so the loader can expose the CPU Vulkan device. |
| `ERROR: mcs not found (mono-mcs package)` | Install Mono 6.8 + `mcs`. |
| `ERROR: Mono framework assemblies not found` | Install the Mono 4.5 framework or set `MONO_FRAMEWORK_DIR`. |
| `FATAL: mono/4.5/System.dll absent ...` | The Mono framework was copied without `-L`; re-run `build-host.sh`/`pack.sh`. |
| `SKIP mono/celeste: ...` | Optional Celeste fixture missing; install it to run the suite. |

## Repository hygiene

`diag-*.txt` files are runtime diagnostic markers written by
`third_party/fna/Tiramisu_FNAPlatform.cs` into the current working directory
(the game directory on console). Running the FNA harness from the repository
root can leave them behind. They are gitignored and are **not** source files;
never `git add` them. Delete any leftovers with `rm diag-*.txt` from the
repository root. `tools/build-test.sh` fails if one is tracked.
