// tiramisu/tests/test_fsb5_vorbis.cpp
// Offline FSB5 Vorbis + stb_vorbis_info regression gate.
//
// The console heap corruption that disabled FSB5 Vorbis decode lived in a
// re-declared stb_vorbis_info that was 4 bytes too short: stb_vorbis_get_info
// returns the struct by value, so the callee overwrote the caller's stack.
// This test pins the layout against the real vendored definition and then
// decodes a known Ogg Vorbis buffer through BOTH the direct Ogg path and an
// FSB5 Vorbis container, twice each, asserting clean, identical PCM.
//
// No game files, no console, no display. The Vorbis sample is
// tests/fixtures/audio/sine22050.ogg (shipped with the repo).
//
// Usage: test_fsb5_vorbis <sine.ogg>
#include "../src/trt/audio_codecs.h"
#include "../src/trt/bridge_fmod_studio.h"
#include "../src/trt/stb_vorbis_abi.h"

#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

// Real values from the vendored definition (tests/test_stb_vorbis_layout.c).
extern "C" {
size_t trt_test_vendor_stb_info_size(void);
size_t trt_test_vendor_stb_info_offset_sample_rate(void);
size_t trt_test_vendor_stb_info_offset_channels(void);
size_t trt_test_vendor_stb_info_offset_setup_memory_required(void);
size_t trt_test_vendor_stb_info_offset_setup_temp_memory_required(void);
size_t trt_test_vendor_stb_info_offset_temp_memory_required(void);
size_t trt_test_vendor_stb_info_offset_max_frame_size(void);
}

namespace {

int g_failures = 0;

#define CHECK(cond, name)                                     \
  do {                                                        \
    if (cond) {                                               \
      std::printf("  PASS %s\n", name);                       \
    } else {                                                  \
      std::printf("  FAIL %s\n", name);                       \
      ++g_failures;                                           \
    }                                                         \
  } while (0)

void put_u32(std::vector<u8>* out, u32 v) {
  out->push_back((u8)(v & 0xFF));
  out->push_back((u8)((v >> 8) & 0xFF));
  out->push_back((u8)((v >> 16) & 0xFF));
  out->push_back((u8)((v >> 24) & 0xFF));
}

void put_u64(std::vector<u8>* out, u64 v) {
  for (int i = 0; i < 8; ++i) out->push_back((u8)((v >> (8 * i)) & 0xFF));
}

bool read_file(const char* path, std::vector<u8>* out) {
  FILE* f = std::fopen(path, "rb");
  if (!f) return false;
  std::fseek(f, 0, SEEK_END);
  const long n = std::ftell(f);
  std::fseek(f, 0, SEEK_SET);
  if (n <= 0) {
    std::fclose(f);
    return false;
  }
  out->resize((size_t)n);
  const size_t got = std::fread(out->data(), 1, out->size(), f);
  std::fclose(f);
  return got == out->size();
}

// Build a one-sample FSB5 bank whose payload is a complete Ogg stream.
// decode_fsb_vorbis accepts an OggS payload directly, so this is a real FSB5
// header/sample-header parse followed by stb_vorbis decode.
std::vector<u8> make_fsb5_vorbis(const std::vector<u8>& ogg, u32 rate,
                                 u32 channels, u32 frames) {
  const u32 kChunkChannels = 1, kChunkFrequency = 2, kChunkVorbis = 11;
  const u32 shdr_size =
      8 + (4 + 1) + (4 + 4) + (4 + 4);  // sample header + 3 chunks
  std::vector<u8> bank;
  bank.reserve(60 + shdr_size + ogg.size());
  bank.insert(bank.end(), {'F', 'S', 'B', '5'});
  put_u32(&bank, 0);          // version
  put_u32(&bank, 1);          // num_samples
  put_u32(&bank, shdr_size);  // sample-header size
  put_u32(&bank, 0);          // name-table size (optional)
  put_u32(&bank, (u32)ogg.size());
  put_u32(&bank, TRT_FSB5_VORBIS);
  // FSB5 header is 60 bytes; bytes 28..59 carry the hash/metadata the
  // decoder skips. The sample table starts at offset 60.
  bank.insert(bank.end(), 32, 0);

  // Sample header: next_chunk=1, freq index, channels-1, data offset 0,
  // frame count. The channel/frequency chunks below are authoritative.
  u32 freq_idx = 8;  // 44100 fallback
  if (rate == 8000) freq_idx = 1;
  else if (rate == 11000) freq_idx = 2;
  else if (rate == 11025) freq_idx = 3;
  else if (rate == 16000) freq_idx = 4;
  else if (rate == 22050) freq_idx = 5;
  else if (rate == 24000) freq_idx = 6;
  else if (rate == 32000) freq_idx = 7;
  else if (rate == 48000) freq_idx = 9;
  u64 raw = 1ull | ((u64)freq_idx << 1) | ((u64)(channels - 1) << 5) |
            ((u64)0 << 6) | ((u64)frames << 34);
  put_u64(&bank, raw);

  put_u32(&bank, 1u | (1u << 1) | (kChunkChannels << 25));
  bank.push_back((u8)channels);
  put_u32(&bank, 1u | (4u << 1) | (kChunkFrequency << 25));
  put_u32(&bank, rate);
  put_u32(&bank, 0u | (4u << 1) | (kChunkVorbis << 25));
  put_u32(&bank, 0x7E24B990u);  // ignored for an OggS payload

  bank.insert(bank.end(), ogg.begin(), ogg.end());
  return bank;
}

int decode_ok(const std::vector<u8>& fsb, trt_decoded_pcm* out,
              const char* label) {
  std::memset(out, 0, sizeof(*out));
  const int rc = trt_fsb5_decode_first_sample(fsb.data(), fsb.size(), out);
  if (rc != 0 || !out->samples || out->frames == 0) {
    std::printf("  FAIL %s: rc=%d samples=%p frames=%u\n", label, rc,
                (void*)out->samples, out->frames);
    ++g_failures;
    return -1;
  }
  return 0;
}

}  // namespace

int main(int argc, char** argv) {
  if (argc < 2) {
    std::fprintf(stderr, "usage: %s <sine.ogg>\n", argv[0]);
    return 2;
  }

  // ---- 1. struct layout: canonical header vs the real vendored definition --
  std::printf("[fsb5/vorbis] stb_vorbis_info layout\n");
  CHECK(sizeof(stb_vorbis_info) == 24, "canonical struct is 24 bytes");
  CHECK(sizeof(stb_vorbis_info) == trt_test_vendor_stb_info_size(),
        "canonical size == vendored size");
  CHECK(offsetof(stb_vorbis_info, sample_rate) ==
            trt_test_vendor_stb_info_offset_sample_rate(),
        "sample_rate offset matches vendored");
  CHECK(offsetof(stb_vorbis_info, channels) ==
            trt_test_vendor_stb_info_offset_channels(),
        "channels offset matches vendored");
  CHECK(offsetof(stb_vorbis_info, setup_memory_required) ==
            trt_test_vendor_stb_info_offset_setup_memory_required(),
        "setup_memory_required offset matches vendored");
  CHECK(offsetof(stb_vorbis_info, setup_temp_memory_required) ==
            trt_test_vendor_stb_info_offset_setup_temp_memory_required(),
        "setup_temp_memory_required offset matches vendored");
  CHECK(offsetof(stb_vorbis_info, temp_memory_required) ==
            trt_test_vendor_stb_info_offset_temp_memory_required(),
        "temp_memory_required offset matches vendored");
  CHECK(offsetof(stb_vorbis_info, max_frame_size) ==
            trt_test_vendor_stb_info_offset_max_frame_size(),
        "max_frame_size offset matches vendored (the 20-byte bug field)");

  // ---- 2. load the fixture ------------------------------------------------
  std::vector<u8> ogg;
  if (!read_file(argv[1], &ogg)) {
    std::printf("SKIP fsb5/vorbis: cannot read %s\n", argv[1]);
    return 0;
  }
  std::printf("[fsb5/vorbis] fixture %s (%zu bytes)\n", argv[1], ogg.size());

  // ---- 2b. guarded stb_vorbis_get_info ABI stress ------------------------
  // The original bug wrote 4 bytes past a 20-byte stack struct. Guard a
  // 24-byte struct with canaries on both sides and call get_info repeatedly;
  // a short declaration would overwrite a canary (and already fails the
  // static_asserts at compile time).
  {
    int err = 0;
    stb_vorbis* v = stb_vorbis_open_memory(ogg.data(), (int)ogg.size(), &err,
                                           nullptr);
    CHECK(v != nullptr, "stb_vorbis_open_memory(fixture) succeeds");
    if (v) {
      struct GuardedInfo {
        unsigned long long pre;
        stb_vorbis_info info;
        unsigned long long post;
      };
      bool guard_ok = true;
      bool fields_ok = true;
      bool max_frame_ok = true;
      for (int i = 0; i < 64; ++i) {
        GuardedInfo g{};
        g.pre = 0x5452545347424955ull;   // "TRTSGBIU"
        g.post = 0x5549424753545254ull;
        g.info = stb_vorbis_get_info(v);
        if (g.pre != 0x5452545347424955ull ||
            g.post != 0x5549424753545254ull) {
          guard_ok = false;
        }
        if (g.info.sample_rate != 22050 || g.info.channels < 1 ||
            g.info.channels > 8)
          fields_ok = false;
        if (g.info.max_frame_size <= 0) max_frame_ok = false;
      }
      CHECK(guard_ok, "stb_vorbis_get_info leaves stack canaries intact");
      CHECK(fields_ok, "stb_vorbis_get_info reports rate=22050 + channels");
      CHECK(max_frame_ok, "stb_vorbis_get_info fills max_frame_size");
      stb_vorbis_close(v);
    }
  }

  // ---- 3. direct Ogg decode through the shared stb_vorbis entry point -----
  trt_decoded_pcm ogg_pcm{};
  const int ogg_rc = trt_decode_audio_buffer(ogg.data(), ogg.size(), &ogg_pcm);
  CHECK(ogg_rc == 0 && ogg_pcm.samples, "direct Ogg decode returns PCM");
  if (ogg_rc == 0 && ogg_pcm.samples) {
    CHECK(ogg_pcm.rate == 22050, "direct Ogg rate == 22050");
    CHECK(ogg_pcm.channels >= 1 && ogg_pcm.channels <= 8,
          "direct Ogg channel count sane");
    CHECK(ogg_pcm.frames > 0, "direct Ogg frames > 0");
    int peak = 0;
    const size_t n = (size_t)ogg_pcm.frames * ogg_pcm.channels;
    for (size_t i = 0; i < n; ++i) {
      const int v = ogg_pcm.samples[i] < 0 ? -ogg_pcm.samples[i]
                                            : ogg_pcm.samples[i];
      if (v > peak) peak = v;
    }
    CHECK(peak > 0, "direct Ogg PCM is non-silent");
    CHECK(peak <= 32767, "direct Ogg PCM stays inside s16 range");
    std::printf("  (direct: %u frames, %u Hz x%u, peak %d)\n", ogg_pcm.frames,
                ogg_pcm.rate, ogg_pcm.channels, peak);
  }

  // ---- 4. the same stream wrapped in a real FSB5 Vorbis container ---------
  std::vector<u8> fsb = make_fsb5_vorbis(
      ogg, ogg_pcm.rate ? ogg_pcm.rate : 22050,
      ogg_pcm.channels ? ogg_pcm.channels : 1,
      ogg_pcm.frames ? ogg_pcm.frames : 22050);
  trt_decoded_pcm fsb_pcm{};
  CHECK(decode_ok(fsb, &fsb_pcm, "FSB5 Vorbis decode") == 0,
        "FSB5 Vorbis bank decodes");
  if (fsb_pcm.samples) {
    CHECK(fsb_pcm.rate == ogg_pcm.rate, "FSB5 rate matches direct decode");
    CHECK(fsb_pcm.channels == ogg_pcm.channels,
          "FSB5 channels match direct decode");
    CHECK(fsb_pcm.frames == ogg_pcm.frames,
          "FSB5 frame count matches direct decode");
    const size_t a = (size_t)fsb_pcm.frames * fsb_pcm.channels;
    const size_t b = (size_t)ogg_pcm.frames * ogg_pcm.channels;
    CHECK(a == b && std::memcmp(fsb_pcm.samples, ogg_pcm.samples, a * 2) == 0,
          "FSB5 PCM is byte-identical to direct decode");
  }

  // ---- 5. repeat decode: stable results, no stack/heap corruption ---------
  // The original bug only showed up as adjacent-stack damage; a repeated
  // decode whose PCM is still identical is a cheap, deterministic canary.
  bool stable = fsb_pcm.samples != nullptr;
  for (int i = 0; i < 32 && stable; ++i) {
    trt_decoded_pcm again{};
    if (decode_ok(fsb, &again, "repeat FSB5 Vorbis decode") != 0) {
      stable = false;
      break;
    }
    const size_t a = (size_t)again.frames * again.channels;
    const size_t b = (size_t)fsb_pcm.frames * fsb_pcm.channels;
    if (a != b || std::memcmp(again.samples, fsb_pcm.samples, a * 2) != 0)
      stable = false;
    std::free(again.samples);
  }
  CHECK(stable, "32 repeat decodes are byte-identical");

  // ---- 6. corrupt containers fail by return code, never by crash ----------
  std::vector<u8> bad = fsb;
  bad[0] = 'X';
  trt_decoded_pcm bad_pcm{};
  CHECK(trt_fsb5_decode_first_sample(bad.data(), bad.size(), &bad_pcm) != 0,
        "bad FSB5 magic rejected");
  CHECK(trt_fsb5_decode_first_sample(fsb.data(), 20, &bad_pcm) != 0,
        "truncated FSB5 rejected");
  CHECK(trt_fsb5_decode_first_sample(nullptr, 0, &bad_pcm) != 0,
        "null buffer rejected");

  std::free(ogg_pcm.samples);
  std::free(fsb_pcm.samples);

  std::printf(g_failures ? "RESULT: %d FAILURES\n" : "RESULT: ALL PASS\n",
              g_failures);
  return g_failures ? 1 : 0;
}
