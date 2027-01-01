// tests/test_stb_vorbis_layout.c
// Compile the vendored stb_vorbis declarations (header-only, no code) and
// report the REAL sizeof/offsetof values of stb_vorbis_info. The C++ side of
// test_fsb5_vorbis compares them against the canonical declarations in
// src/trt/stb_vorbis_abi.h, so a divergence between the vendor definition and
// the bridge declarations is a hard failure rather than a stack overflow.
#include <stddef.h>

#ifndef STB_VORBIS_NO_STDIO
#define STB_VORBIS_NO_STDIO
#endif
#define STB_VORBIS_HEADER_ONLY
#include "../src/trt/vendor_stb_vorbis.c"

size_t trt_test_vendor_stb_info_size(void) {
  return sizeof(stb_vorbis_info);
}

size_t trt_test_vendor_stb_info_offset_sample_rate(void) {
  return offsetof(stb_vorbis_info, sample_rate);
}

size_t trt_test_vendor_stb_info_offset_channels(void) {
  return offsetof(stb_vorbis_info, channels);
}

size_t trt_test_vendor_stb_info_offset_setup_memory_required(void) {
  return offsetof(stb_vorbis_info, setup_memory_required);
}

size_t trt_test_vendor_stb_info_offset_setup_temp_memory_required(void) {
  return offsetof(stb_vorbis_info, setup_temp_memory_required);
}

size_t trt_test_vendor_stb_info_offset_temp_memory_required(void) {
  return offsetof(stb_vorbis_info, temp_memory_required);
}

size_t trt_test_vendor_stb_info_offset_max_frame_size(void) {
  return offsetof(stb_vorbis_info, max_frame_size);
}
