// tiramisu/tests/test_fna_alias.cpp
// Offline harness for the XNA/MonoGame/FNA managed-assembly alias remap.
// Runs a compiled title (probe_alias_title.cs) through trt_mono_run with only
// FNA's Microsoft.Xna.Framework.dll on the assembly path. The title's own
// reference is MonoGame.Framework or FNA; the native preload hook must resolve
// it to the FNA core. No game files, no display.
//
// Usage: test_fna_alias <probe-exe> <fna-out-dir> <libmono.so>
// Missing inputs => SKIP (exit 0).
#include <cstdio>
#include <cstring>
#include <string>

#include <sys/stat.h>

#include "../src/trt/mono_host.h"
#include "../src/trt/trt.h"

namespace {

bool file_exists(const char* path) {
  struct stat st;
  return path && ::stat(path, &st) == 0;
}

}  // namespace

int main(int argc, char** argv) {
  if (argc < 4) {
    std::fprintf(stderr,
                 "usage: %s <probe-exe> <fna-out-dir> <libmono.so>\n",
                 argv[0]);
    return 2;
  }
  const char* probe_exe = argv[1];
  const char* fna_out = argv[2];
  const char* libmono = argv[3];

  if (!file_exists(probe_exe)) {
    std::printf("SKIP fna/alias: no probe at %s\n", probe_exe);
    return 0;
  }
  const std::string core_dll =
      std::string(fna_out) + "/Microsoft.Xna.Framework.dll";
  if (!file_exists(core_dll.c_str()) || !file_exists(libmono)) {
    std::printf("SKIP fna/alias: missing FNA core or libmono\n");
    return 0;
  }

  std::printf("[harness] fna/alias: probe=%s\n", probe_exe);
  trt_mono_config cfg = {};
  cfg.exe_path = probe_exe;
  cfg.libmono_path = libmono;
  cfg.assemblies_path = fna_out;
  cfg.fna_platform = "tiramisu";
  cfg.domain_name = "tiramisu-fna-alias";

  int exit_code = 0;
  const int rc = trt_mono_run(&cfg, nullptr, 0, &exit_code);
  if (rc == TRT_OK && exit_code == 0) {
    std::printf("PASS fna/alias: probe green\n");
    return 0;
  }
  std::printf("FAIL fna/alias: trt_mono_run rc=%d (%s) probe exit=%d err=%s\n",
              rc, trt_errstr(rc), exit_code, trt_mono_last_error());
  return 1;
}
