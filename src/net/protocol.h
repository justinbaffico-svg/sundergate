#pragma once
#include "sim/sim.h"
#include <span>

namespace sg::net {
// Little-endian, one ordered frame per server tick. A snapshot baseline of 0
// means default constructed state. World chunks cover the state AFTER joinTick.
// Subsequent ticks include edits even while the remaining chunks are in flight.
constexpr u8 VERSION = 1, INPUT = 1, FRAME = 2;
enum Flags : u8 { SNAP = 1, HASH = 2, SAVE_PART = 4, BEGIN = 8, SUNDER = 16 };
constexpr size_t INPUT_SIZE = 25, CHUNK_SIZE = 8192, MAX_SAVE = 8 << 20, MAX_FRAME = 1 << 20;
constexpr int HISTORY = 32;
using Bytes = std::vector<u8>;
struct Writer {
  Bytes& b;
  void byte(u8 n) { b.push_back(n); }
  void word(u16 n) {
    byte(u8(n));
    byte(u8(n >> 8));
  }
  void number(u32 n) {
    word(u16(n));
    word(u16(n >> 16));
  }
};
struct Reader {
  std::span<const u8> b;
  bool ok = true;
  std::span<const u8> take(size_t n) {
    if (n > b.size()) {
      ok = false;
      return {};
    }
    auto s = b.first(n);
    b = b.subspan(n);
    return s;
  }
  u8 byte() {
    auto s = take(1);
    return s.empty() ? 0 : s.front();
  }
  u16 word() {
    u16 lo = byte();
    return lo | u16(byte() << 8);
  }
  u32 number() {
    u32 lo = word();
    return lo | (u32(word()) << 16);
  }
  bool done() const { return ok && b.empty(); }
};
struct Input {
  InputCmd cmd;
  u32 ack = 0;
  bool resync = false;
};
void encodeInput(Bytes&, const Input&);
bool decodeInput(Reader, Input&);
void encodeSnapshot(Writer, const MatchState&, const MatchState& base, int owner);
bool decodeSnapshot(Reader&, MatchState& patchedBase, int owner);
void encodeOp(Writer, const TerrainOp&);
bool decodeOp(Reader&, TerrainOp&);
void encodeEvent(Writer, const GameEvent&);
bool decodeEvent(Reader&, GameEvent&);
} // namespace sg::net
