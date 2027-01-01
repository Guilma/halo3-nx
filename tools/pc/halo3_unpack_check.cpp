// halo3 - for tests: unpacks each block of the map files with halo3/src/halo3_unpack.h into a copy, lets the game's own loop
// do it for real, and compares (-DHALO3_CHECK=ON, tools/pc/README.md). It takes the place of halo3/src/halo3_unpack.cpp.
#include "generated/default/halo3_pch.h"

#include <rex/ppc/hook.h>

#include <atomic>
#include <chrono>
#include <cstdio>
#include <vector>

#include "src/halo3_unpack.h"

REX_EXTERN(__imp__sub_82315B70);

REX_HOOK_RAW(sub_82315B70) {
  using namespace halo3::unpack;
  static std::atomic<uint64_t> blocks, bytes, ended, different, ours_ns, theirs_ns;
  const uint32_t stream = ctx.r3.u32, to = REX_LOAD_U32(stream + 6160), begin = REX_LOAD_U32(stream + 6156);
  const uint8_t* const at = REX_RAW_ADDR(stream);
  const size_t before = to - begin, room = REX_LOAD_U32(stream + 6164), left = REX_LOAD_U32(stream + 6152);
  std::vector<uint8_t> copy(REX_RAW_ADDR(begin), REX_RAW_ADDR(begin) + before);
  copy.resize(before + room);
  Place p{REX_LOAD_U64(stream), REX_LOAD_U32(stream + 8) + 32, REX_RAW_ADDR(REX_LOAD_U32(stream + 6148)), left, copy.data() + before, room};
  const auto now = [] { return std::chrono::steady_clock::now(); };
  const auto start = now();
  const bool end = Unpack({at + 356, at + 3428}, {at + 1380, at + 5732}, copy.data(), p);
  const auto middle = now();
  __imp__sub_82315B70(ctx, base);
  const auto finish = now();

  const size_t made = room - p.room;
  bool same = std::memcmp(REX_RAW_ADDR(to), copy.data() + before, made) == 0;
  if (end) {
    same = same && REX_LOAD_U64(stream) == p.bits && REX_LOAD_U32(stream + 8) == p.count - 32 && REX_LOAD_U32(stream + 6152) == p.left &&
           REX_LOAD_U32(stream + 6164) == p.room && REX_RAW_ADDR(REX_LOAD_U32(stream + 6148)) == p.next;
    ++ended, ours_ns += std::chrono::nanoseconds(middle - start).count(), theirs_ns += std::chrono::nanoseconds(finish - middle).count();
    bytes += made;
  }
  if (!same) ++different;
  if (const uint64_t n = ++blocks; n % 200 == 0) {
    std::fprintf(stderr, "unpacking: %llu blocks, %llu of them by ours to the end, %.0f KB each, %llu different; game %.0f MB/s, ours %.0f\n",
                 (unsigned long long)n, (unsigned long long)ended, bytes / 1024.0 / ended, (unsigned long long)different,
                 bytes * 1e3 / theirs_ns, bytes * 1e3 / ours_ns);
  }
}
