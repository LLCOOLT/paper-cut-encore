// A replay's file (docs/REPLAYS.md): its bytes, written and read. The games' own sides (Paper Cut's: port/settings/features/
// replay.cpp) say what goes into it and what is done with it.
//
// The file, little-endian ("bytes": a u32 length, then them):
//   "PCRPLAY1"; bytes Paper Cut's version, the disc's ID, the mods, the name,
//   the date; u64 the clock's base; u8 the start (0 the title, 1 a save),
//   u8 its card slot; bytes the settings ("key=value" lines: every one but
//   this device's own); u32 card files, each bytes name, bytes data; bytes
//   the start save (a .gci, or none); u32 frames; u32 runs, each u32 frames
//   and 2 x 16 bytes (both players' controllers, as online co-op's); u32
//   checks, each u32 frame and u64 fingerprint (every 600 frames); then,
//   optional, the ghost track ("GHST...") and a leaderboard run's "MODE"
//   trailer (u32 6, u8 the board, u8 finished, u32 the run's frames), then
//   Master Quest's set ("MQST", bytes its text, "" the curated one: the
//   playback plays it whatever master_quest_sets.txt has), then the built-in
//   randomizer's settings ("RAND", bytes their JSON: the open world's new
//   files and the classic randomizer's start take them, whatever this
//   player's randomizer.json has), then the file's format and game logic
//   ("VERS", u32 8, u32 format, u32 logic: port/include/port/replay_compat.h;
//   files before 0.6.0 have none, and are known by their version string), then,
//   when a file loaded in it was saved in a chapter played again, "CHAP" and
//   bytes, one for each file loaded (portReplayChapters; 1.0 on, older builds
//   leave what follows VERS).
// Last, optional: "HOST", bytes, what a game of another kind keeps of its start.
#pragma once

#include "port/boards.h"
#include "port/playmodes.h"
#include "port/replay.h"
#include "port/replay_compat.h"

#include <cstring>
#include <string>
#include <utility>
#include <vector>

namespace port_replay_file {

constexpr const char kMagic[8] = {'P', 'C', 'R', 'P', 'L', 'A', 'Y', '1'};
// three or four players: a pad count after the frames, then that many pads a run (older builds
// don't open these; a replay with controllers 3 and 4 never there is still written as PCRPLAY1)
constexpr const char kMagic2[8] = {'P', 'C', 'R', 'P', 'L', 'A', 'Y', '2'};

// controllers 3 and 4 are there in some run (the replay needs PCRPLAY2)
inline bool usesMorePads(const std::vector<PortReplayRun>& runs) {
  for (const PortReplayRun& run : runs) {
    for (int i = PORT_REPLAY_PADS_OLD; i < PORT_REPLAY_PADS; i++) {
      if (static_cast<signed char>(run.pads[i][10]) != -1) { // (the pad's err: PAD_ERR_NO_CONTROLLER)
        return true;
      }
    }
  }
  return false;
}

// --- the file's bytes ---

struct Writer {
  std::string b;
  void u8(unsigned v) { b.push_back(static_cast<char>(v)); }
  void u32(unsigned v) {
    for (int i = 0; i < 4; i++) {
      u8((v >> (8 * i)) & 255);
    }
  }
  void u64(unsigned long long v) {
    u32(static_cast<unsigned>(v));
    u32(static_cast<unsigned>(v >> 32));
  }
  void bytes(const std::string& s) {
    u32(static_cast<unsigned>(s.size()));
    b += s;
  }
};

struct Reader {
  const unsigned char* p;
  size_t left;
  bool ok = true;
  unsigned u8() {
    if (left < 1) {
      ok = false;
      return 0;
    }
    left--;
    return *p++;
  }
  unsigned u32() {
    unsigned v = 0;
    for (int i = 0; i < 4; i++) {
      v |= u8() << (8 * i);
    }
    return v;
  }
  unsigned long long u64() {
    const unsigned long long lo = u32();
    return lo | (static_cast<unsigned long long>(u32()) << 32);
  }
  std::string bytes() {
    const unsigned n = u32();
    if (!ok || n > left) {
      ok = false;
      return {};
    }
    std::string s(reinterpret_cast<const char*>(p), n);
    p += n;
    left -= n;
    return s;
  }
};

struct Replay {
  std::string version, game, mods, name, date;
  unsigned long long base = 0;
  unsigned start = 0, slot = 3;
  std::string settings;
  std::vector<std::pair<std::string, std::string>> card;
  std::string save;
  unsigned frames = 0;
  std::vector<PortReplayRun> runs;
  std::vector<PortReplayCheck> checks;
  std::string ghost; // the ghost track ("GHST...", ghost_aurora.c), or none: after the checks, older builds stop before it
  // a leaderboard run's (port/include/port/boards.h): its board (-1 none), whether it finished, its time in frames
  int board = -1;
  unsigned boardDone = 0, boardFrames = 0;
  // Master Quest's set as the recording had it (portMasterQuestSelectedText); none in older replays
  bool hasMasterQuest = false;
  std::string masterQuest;
  // the built-in randomizer's settings (ttyd_rando.h: the open world's new files, the classic's start); none in older replays
  bool hasRando = false;
  std::string rando;
  // the file's format and game logic (replay_compat.h): from its VERS trailer, or, in a file before it, its
  // format from its version string and its logic 0 (portReplayCompat places it by the version string)
  int format = PORT_REPLAY_FORMAT;
  int logic = PORT_GAME_LOGIC;
  std::string chapters; // the chapter played again each file loaded in it went on in (portReplayChapters), "" none
  // what a game of another kind keeps of its start beside the save (Paper Cut Encore's random numbers, clock and answers
  // that depend on the device); the GameCube game's replays have none
  std::string host;
  // a later Paper Cut's file (a magic after PCRPLAY2): only its version string is read
  bool newerFile = false;
};

constexpr char kModeTag[4] = {'M', 'O', 'D', 'E'};
constexpr char kMasterQuestTag[4] = {'M', 'Q', 'S', 'T'};
constexpr char kRandoTag[4] = {'R', 'A', 'N', 'D'};
constexpr char kVersTag[4] = {'V', 'E', 'R', 'S'};
constexpr char kHostTag[4] = {'H', 'O', 'S', 'T'};
constexpr char kChapterTag[4] = {'C', 'H', 'A', 'P'};

// the ghost track's length at p (ghost_aurora.c's layout), or left when it can't be told
inline size_t ghostLength(const unsigned char* p, size_t left) {
  auto at = [&](size_t o) -> unsigned {
    return o + 4 <= left ? unsigned(p[o]) | unsigned(p[o + 1]) << 8 | unsigned(p[o + 2]) << 16 | unsigned(p[o + 3]) << 24
                         : 0xFFFFFFFFu;
  };
  size_t o = 8;
  const unsigned maps = at(o);
  if (maps > 4096) {
    return left;
  }
  o += 4 + size_t(maps) * 16;
  const unsigned anims = at(o);
  if (anims > 4096) {
    return left;
  }
  o += 4 + size_t(anims) * 32;
  const unsigned samples = at(o);
  if (samples > 0x1000000) {
    return left;
  }
  o += 4 + size_t(samples) * 20;
  return o <= left ? o : left;
}

inline std::string encode(const Replay& r) {
  Writer w;
  const bool four = usesMorePads(r.runs);
  const int pads = four ? PORT_REPLAY_PADS : PORT_REPLAY_PADS_OLD;
  w.b.assign(four ? kMagic2 : kMagic, sizeof(kMagic));
  w.bytes(r.version);
  w.bytes(r.game);
  w.bytes(r.mods);
  w.bytes(r.name);
  w.bytes(r.date);
  w.u64(r.base);
  w.u8(r.start);
  w.u8(r.slot);
  w.bytes(r.settings);
  w.u32(static_cast<unsigned>(r.card.size()));
  for (const auto& [name, data] : r.card) {
    w.bytes(name);
    w.bytes(data);
  }
  w.bytes(r.save);
  w.u32(r.frames);
  if (four) {
    w.u8(static_cast<unsigned>(pads));
  }
  w.u32(static_cast<unsigned>(r.runs.size()));
  for (const PortReplayRun& run : r.runs) {
    w.u32(run.frames);
    w.b.append(reinterpret_cast<const char*>(run.pads), static_cast<size_t>(pads) * PORT_REPLAY_PAD_BYTES);
  }
  w.u32(static_cast<unsigned>(r.checks.size()));
  for (const PortReplayCheck& c : r.checks) {
    w.u32(c.frame);
    w.u64(c.hash);
  }
  w.b += r.ghost;
  if (r.board >= 0) {
    w.b.append(kModeTag, 4);
    w.u32(6);
    w.u8(static_cast<unsigned>(r.board));
    w.u8(r.boardDone);
    w.u32(r.boardFrames);
  }
  if (r.hasMasterQuest) {
    // (after MODE: builds before it stop at MODE, or at a tag that isn't MODE)
    w.b.append(kMasterQuestTag, 4);
    w.bytes(r.masterQuest);
  }
  if (r.hasRando) {
    // (after MQST: builds before it leave what follows MQST)
    w.b.append(kRandoTag, 4);
    w.bytes(r.rando);
  }
  // the format and the game logic, last (builds before it leave what follows RAND); an older file written
  // again (a board's upload) keeps its own logic, 0 when its version string doesn't place it
  w.b.append(kVersTag, 4);
  w.u32(8);
  w.u32(PORT_REPLAY_FORMAT);
  w.u32(static_cast<unsigned>(r.logic > 0 ? r.logic : 0));
  if (!r.host.empty()) {
    w.b.append(kHostTag, 4);
    w.bytes(r.host);
  }
  // (after HOST: a game that has one and knows no chapters reads it right after VERS)
  if (!r.chapters.empty()) {
    w.b.append(kChapterTag, 4);
    w.bytes(r.chapters);
  }
  return w.b;
}

// headerOnly: up to the settings (the list's). A later Paper Cut's file (PCRPLAY3 on) is read as far as its
// version string (which every format keeps first), newerFile set: what it says why it can't play.
inline bool decode(const std::string& data, Replay& r, bool headerOnly = false) {
  const int magic = portReplayMagicNumber(reinterpret_cast<const unsigned char*>(data.data()), data.size());
  if (magic > 2) {
    Reader head{reinterpret_cast<const unsigned char*>(data.data()) + sizeof(kMagic), data.size() - sizeof(kMagic)};
    r.version = head.bytes();
    r.game = head.bytes();
    r.newerFile = true;
    r.format = PORT_REPLAY_FORMAT + 1;
    return head.ok;
  }
  if (data.size() < sizeof(kMagic) || (std::memcmp(data.data(), kMagic, sizeof(kMagic)) != 0 &&
                                       std::memcmp(data.data(), kMagic2, sizeof(kMagic2)) != 0)) {
    return false;
  }
  const bool four = std::memcmp(data.data(), kMagic2, sizeof(kMagic2)) == 0;
  Reader rd{reinterpret_cast<const unsigned char*>(data.data()) + sizeof(kMagic), data.size() - sizeof(kMagic)};
  r.version = rd.bytes();
  r.game = rd.bytes();
  r.mods = rd.bytes();
  r.name = rd.bytes();
  r.date = rd.bytes();
  r.base = rd.u64();
  r.start = rd.u8();
  r.slot = rd.u8();
  // (a file before the VERS trailer: 0.3.0's or 0.4.x/0.5.x's layout, its logic placed by its version string)
  r.format = portReplayFormatOf(r.version.c_str());
  r.logic = 0;
  if (headerOnly || !rd.ok) {
    return rd.ok;
  }
  r.settings = rd.bytes();
  const unsigned files = rd.u32();
  for (unsigned i = 0; i < files && rd.ok; i++) {
    std::string name = rd.bytes();
    std::string bytes = rd.bytes();
    r.card.emplace_back(std::move(name), std::move(bytes));
  }
  r.save = rd.bytes();
  r.frames = rd.u32();
  const unsigned pads = four ? rd.u8() : PORT_REPLAY_PADS_OLD;
  if (pads < PORT_REPLAY_PADS_OLD || pads > PORT_REPLAY_PADS) {
    return false;
  }
  const size_t bytes = static_cast<size_t>(pads) * PORT_REPLAY_PAD_BYTES;
  const unsigned runs = rd.u32();
  for (unsigned i = 0; i < runs && rd.ok; i++) {
    PortReplayRun run{};
    run.frames = rd.u32();
    if (rd.left < bytes) {
      rd.ok = false;
      break;
    }
    std::memcpy(run.pads, rd.p, bytes);
    for (unsigned k = pads; k < PORT_REPLAY_PADS; k++) {
      run.pads[k][10] = 0xFF; // (not in the file: no controller there, PAD_ERR_NO_CONTROLLER)
    }
    rd.p += bytes;
    rd.left -= bytes;
    r.runs.push_back(run);
  }
  const unsigned checks = rd.u32();
  for (unsigned i = 0; i < checks && rd.ok; i++) {
    PortReplayCheck c{};
    c.frame = rd.u32();
    c.hash = rd.u64();
    r.checks.push_back(c);
  }
  if (rd.ok && portGhostHasTrack(rd.p, rd.left)) {
    const size_t n = ghostLength(rd.p, rd.left);
    r.ghost.assign(reinterpret_cast<const char*>(rd.p), n);
    rd.p += n;
    rd.left -= n;
  }
  if (rd.ok && rd.left >= 8 && std::memcmp(rd.p, kModeTag, 4) == 0) {
    rd.p += 4;
    rd.left -= 4;
    const unsigned size = rd.u32();
    if (size >= 6 && size <= rd.left) {
      const unsigned board = rd.u8();
      r.boardDone = rd.u8();
      r.boardFrames = rd.u32();
      r.board = board < PORT_BOARD_COUNT ? int(board) : -1;
      rd.p += size - 6; // (a longer trailer from a later build: the rest skipped)
      rd.left -= size - 6;
    }
  }
  if (rd.ok && rd.left >= 8 && std::memcmp(rd.p, kMasterQuestTag, 4) == 0) {
    rd.p += 4;
    rd.left -= 4;
    Reader mq = rd;
    std::string text = mq.bytes();
    if (mq.ok) {
      r.masterQuest = std::move(text);
      r.hasMasterQuest = true;
      rd = mq;
    }
  }
  if (rd.ok && rd.left >= 8 && std::memcmp(rd.p, kRandoTag, 4) == 0) {
    rd.p += 4;
    rd.left -= 4;
    Reader rr = rd;
    std::string text = rr.bytes();
    if (rr.ok) {
      r.rando = std::move(text);
      r.hasRando = true;
      rd = rr;
    }
  }
  if (rd.ok && rd.left >= 16 && std::memcmp(rd.p, kVersTag, 4) == 0) {
    Reader vr{rd.p + 4, rd.left - 4};
    const unsigned size = vr.u32();
    if (vr.ok && size >= 8 && size <= vr.left) {
      const unsigned format = vr.u32();
      const unsigned logic = vr.u32();
      r.format = format > 0 && format < 0x10000 ? int(format) : PORT_REPLAY_FORMAT + 1;
      r.logic = logic < 0x10000 ? int(logic) : 0x10000;
      vr.p += size - 8; // (a longer trailer from a later build: the rest skipped)
      vr.left -= size - 8;
      rd = vr;
    }
  }
  if (rd.ok && rd.left >= 8 && std::memcmp(rd.p, kHostTag, 4) == 0) {
    Reader hr{rd.p + 4, rd.left - 4};
    std::string bytes = hr.bytes();
    if (hr.ok) {
      r.host = std::move(bytes);
      rd = hr;
    }
  }
  if (rd.ok && rd.left >= 8 && std::memcmp(rd.p, kChapterTag, 4) == 0) {
    Reader cr{rd.p + 4, rd.left - 4};
    r.chapters = cr.bytes();
  }
  return rd.ok;
}

} // namespace port_replay_file
