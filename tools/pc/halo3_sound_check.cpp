// halo3 - for tests: runs the game's own equalizer and ours on the same sound and compares what they write
// (-DHALO3_CHECK=ON, tools/pc/README.md). It takes the place of halo3/src/halo3_equalizer.cpp in the Q10 library.
#include "generated/q10/halo3_pch.h"

#include <rex/ppc/hook.h>

#undef REX_HOOK_RAW
#define REX_HOOK_RAW(name) static REX_FUNC(Ours)
#include "src/halo3_equalizer.cpp"
#undef REX_HOOK_RAW
#define REX_HOOK_RAW(name) REX_DETAIL_HOOK_DEFINE(name)

#include <atomic>
#include <chrono>
#include <cstdio>
#include <vector>

REX_HOOK_RAW(sub_8B910090) {
  static std::atomic<uint64_t> calls, samples, different, theirs_ns, ours_ns, filters;
  const uint8_t* const out = REX_RAW_ADDR(ctx.r6.u32);
  const uint32_t format = Load<uint32_t>(REX_RAW_ADDR(ctx.r3.u32) + 8), bands = Load<uint32_t>(REX_RAW_ADDR(ctx.r9.u32)) + 1;
  const int32_t n = ctx.r5.s32;
  if (format != kFloats || n <= 0) {
    __imp__sub_8B910090(ctx, base);
    return;
  }
  const size_t size = size_t(n) * Load<uint32_t>(out + 4) * 4, past = 8 + 12 * size_t(bands);
  uint8_t* const sound = REX_RAW_ADDR(Load<uint32_t>(out));
  uint8_t* const history = REX_RAW_ADDR(ctx.r10.u32);
  const std::vector<uint8_t> sound_before(sound, sound + size), history_before(history, history + past);
  const PPCContext before = ctx;
  const auto now = [] { return std::chrono::steady_clock::now(); };
  const auto start = now();
  Ours(ctx, base);
  const auto middle = now();
  const std::vector<uint8_t> sound_ours(sound, sound + size), history_ours(history, history + past);
  std::memcpy(sound, sound_before.data(), size), std::memcpy(history, history_before.data(), past);
  ctx = before;
  const auto again = now();
  __imp__sub_8B910090(ctx, base);
  theirs_ns += std::chrono::nanoseconds(now() - again).count(), ours_ns += std::chrono::nanoseconds(middle - start).count();
  // The third word of a band's history is nobody's.
  if (std::memcmp(sound, sound_ours.data(), size) || std::memcmp(history, history_ours.data(), past)) ++different;
  samples += n, filters += bands;
  if (const uint64_t c = ++calls; c % 5000 == 0) {
    std::fprintf(stderr, "equalizer: %llu calls, %.1f bands and %.0f samples each, %llu different; game %.2f us, ours %.2f us a call\n",
                 (unsigned long long)c, double(filters) / c, double(samples) / c, (unsigned long long)different.load(),
                 theirs_ns / 1e3 / c, ours_ns / 1e3 / c);
  }
}
