// tiramisu/src/trt/stb_vorbis_abi.h
// Single source of truth for the stb_vorbis entry points and the
// stb_vorbis_info struct layout.
//
// History: FSB5 Vorbis decode was disabled on console because each bridge
// re-declared stb_vorbis_info locally and bridge_fmod_studio.cpp's copy
// omitted `int max_frame_size` (20 bytes instead of 24). stb_vorbis_get_info
// returns the struct by value, so the callee wrote 4 bytes past the caller's
// stack local and corrupted adjacent pointers ("AV in get_decoded").
//
// Every translation unit that calls into vendor_stb_vorbis.c must include
// this header rather than re-declaring the API. The static_asserts below pin
// the exact SysV/MSVC x64 layout of the vendored 1.24 definition, so a future
// edit that drops or reorders a field fails to compile instead of silently
// overflowing the caller's stack again.
#ifndef TIRAMISU_STB_VORBIS_ABI_H
#define TIRAMISU_STB_VORBIS_ABI_H

#ifdef __cplusplus
extern "C" {
#endif

typedef struct stb_vorbis stb_vorbis;

typedef struct stb_vorbis_info {
  unsigned int sample_rate;
  int channels;
  unsigned int setup_memory_required;
  unsigned int setup_temp_memory_required;
  unsigned int temp_memory_required;
  int max_frame_size;
} stb_vorbis_info;

stb_vorbis* stb_vorbis_open_memory(const unsigned char* data, int len,
                                   int* error_ret, const void* alloc);
void stb_vorbis_close(stb_vorbis* f);
stb_vorbis_info stb_vorbis_get_info(stb_vorbis* f);
int stb_vorbis_get_frame_short_interleaved(stb_vorbis* f, int num_c,
                                           short* buffer, int num_shorts);

#ifdef __cplusplus
}  // extern "C"
#endif

#if defined(__cplusplus)
#include <cstddef>

static_assert(sizeof(stb_vorbis_info) == 24,
              "stb_vorbis_info must be the 24-byte vendored 1.24 layout");
static_assert(offsetof(stb_vorbis_info, sample_rate) == 0,
              "stb_vorbis_info::sample_rate must be at offset 0");
static_assert(offsetof(stb_vorbis_info, channels) == 4,
              "stb_vorbis_info::channels must be at offset 4");
static_assert(offsetof(stb_vorbis_info, setup_memory_required) == 8,
              "stb_vorbis_info::setup_memory_required must be at offset 8");
static_assert(offsetof(stb_vorbis_info, setup_temp_memory_required) == 12,
              "stb_vorbis_info::setup_temp_memory_required must be at offset 12");
static_assert(offsetof(stb_vorbis_info, temp_memory_required) == 16,
              "stb_vorbis_info::temp_memory_required must be at offset 16");
static_assert(offsetof(stb_vorbis_info, max_frame_size) == 20,
              "stb_vorbis_info::max_frame_size must be at offset 20");
#endif

#endif  // TIRAMISU_STB_VORBIS_ABI_H
