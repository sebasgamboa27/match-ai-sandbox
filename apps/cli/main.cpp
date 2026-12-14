// Headless runner: simulate a match and print its hash and stats.
//   masim --seed 42 --ticks 36000                 final hash + stats as one JSON line
//   masim --seed 42 --ticks 3600 --hash-every 600  "tick hash" lines (for cross-platform diffs)
//   masim --seed 42 --events                       event log
#include <cinttypes>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <string>

#include "ai/flat_brain.h"
#include "ai/utility_brain.h"
#include "sim/match.h"

using namespace masim;

namespace {

const Brain* brainByName(const std::string& n) {
  static const FlatBrain flat;
  static const UtilityBrain utility;
  if (n == "flat") return &flat;
  if (n == "utility") return &utility;
  std::fprintf(stderr, "unknown brain '%s'\n", n.c_str());
  std::exit(2);
}

long long parseInt(const char* s, const char* flag) {
  char* end = nullptr;
  const long long v = std::strtoll(s, &end, 10);
  if (end == s || *end != '\0') {
    std::fprintf(stderr, "%s expects a number, got '%s'\n", flag, s);
    std::exit(2);
  }
  return v;
}

int run(int argc, char** argv) {
  std::uint64_t seed = 1;
  int ticks = 10 * 60 * kHz;   // ten minutes of match time
  int hashEvery = 0;
  int traceEvery = 0;
  bool events = false;
  std::string home = "utility", away = "utility";
  for (int i = 1; i < argc; ++i) {
    const char* a = argv[i];
    auto next = [&]() -> const char* {
      if (i + 1 >= argc) {
        std::fprintf(stderr, "missing value for %s\n", a);
        std::exit(2);
      }
      return argv[++i];
    };
    if (!std::strcmp(a, "--seed"))
      seed = static_cast<std::uint64_t>(parseInt(next(), a));
    else if (!std::strcmp(a, "--ticks"))
      ticks = static_cast<int>(parseInt(next(), a));
    else if (!std::strcmp(a, "--hash-every"))
      hashEvery = static_cast<int>(parseInt(next(), a));
    else if (!std::strcmp(a, "--events"))
      events = true;
    else if (!std::strcmp(a, "--trace"))
      traceEvery = static_cast<int>(parseInt(next(), a));
    else if (!std::strcmp(a, "--home"))
      home = next();
    else if (!std::strcmp(a, "--away"))
      away = next();
    else {
      std::fprintf(stderr, "usage: masim [--seed N] [--ticks N] [--hash-every N] [--events] [--trace N] [--home B] [--away B]\n");
      return 2;
    }
  }

  Match m(seed, brainByName(home), brainByName(away));
  for (int t = 0; t < ticks; ++t) {
    m.step();
    if (events) {
      for (const Event& e : m.drainEvents()) std::printf("%7d %-12s a=%d b=%d\n", e.tick, eventName(e.type), e.a, e.b);
    } else {
      m.drainEvents();
    }
    if (hashEvery > 0 && m.state().tick % hashEvery == 0) std::printf("%d %016" PRIx64 "\n", m.state().tick, m.hash());
    if (traceEvery > 0 && m.state().tick % traceEvery == 0) {
      const MatchState& st = m.state();
      const int o = st.ball.owner;
      std::printf("t=%6d phase=%d ball=(%5.1f,%5.1f,%4.1f) v=%5.1f owner=%3d", st.tick, static_cast<int>(st.phase), st.ball.pos.x,
                  st.ball.pos.y, st.ball.pos.z, len(st.ball.vel), o);
      if (o >= 0)
        std::printf(" team=%d state=%s", st.players[static_cast<std::size_t>(o)].team,
                    m.debug(st.players[static_cast<std::size_t>(o)].team)
                        .players[static_cast<std::size_t>(st.players[static_cast<std::size_t>(o)].slot)]
                        .state);
      std::printf("\n");
    }
  }

  const Stats& st = m.state().stats;
  auto pct = [](int a, int b) { return b > 0 ? 100.0 * a / b : 0.0; };
  const int poss = st.possession[0] + st.possession[1];
  std::printf("{\"seed\":%" PRIu64 ",\"ticks\":%d,\"home\":\"%s\",\"away\":\"%s\",\"hash\":\"%016" PRIx64
              "\","
              "\"goals\":[%d,%d],\"shots\":[%d,%d],\"on_target\":[%d,%d],\"passes\":[%d,%d],\"pass_pct\":[%.1f,%.1f],"
              "\"tackles\":[%d,%d],\"possession\":[%.1f,%.1f]}\n",
              seed, ticks, home.c_str(), away.c_str(), m.hash(), st.goals[0], st.goals[1], st.shots[0], st.shots[1],
              st.onTarget[0], st.onTarget[1], st.passes[0], st.passes[1], pct(st.passesDone[0], st.passes[0]),
              pct(st.passesDone[1], st.passes[1]), st.tackles[0], st.tackles[1], pct(st.possession[0], poss),
              pct(st.possession[1], poss));
  return 0;
}

}   // namespace

int main(int argc, char** argv) {
  try {
    return run(argc, argv);
  } catch (const std::exception& e) {
    std::fprintf(stderr, "masim: %s\n", e.what());
    return 1;
  }
}
