// tiramisu/tests/test_install_target.cpp
// Offline verification for issue #28: internal drive install paths and target
// validation shared by LAN uploads, portal imports and the USB installer.
#include "../src/host/install_target.h"

#include <cstdint>
#include <cstdio>
#include <string>

static int g_pass = 0, g_fail = 0;

#define CHECK(cond, msg)                                    \
  do {                                                      \
    if (cond) {                                             \
      ++g_pass;                                             \
      printf("  ok: %s\n", (msg));                          \
    } else {                                                \
      ++g_fail;                                             \
      printf("  FAIL: %s (line %d)\n", (msg), __LINE__);    \
    }                                                       \
  } while (0)

using longan::choose_install_storage;
using longan::install_incoming_dir;
using longan::install_space_sufficient;
using longan::install_target_label;
using longan::validate_install_destination;
using longan::validate_install_root;

int main() {
  printf("=== Install target selection & validation (issue #28) ===\n");

  const std::string local_state =
      "U:\\Users\\UserMgr0\\AppData\\Local\\Packages\\Xan.Tiramisu_x81jywntpvgne\\LocalState";
  const std::string u_games = local_state + "\\games";
  const std::string u_incoming = local_state + "\\incoming";
  const std::string d_games = "D:\\DevelopmentFiles\\TiramisuGames";
  const std::string d_incoming = "D:\\DevelopmentFiles\\TiramisuIncoming";

  // --- Incoming/staging directory lives on the same volume as the games root ---
  CHECK(install_incoming_dir(u_games) == u_incoming,
        "LocalState U: games root stages in LocalState\\incoming");
  CHECK(install_incoming_dir(d_games) == d_incoming,
        "Dev Drive D: games root stages on D:\\DevelopmentFiles\\TiramisuIncoming");
  CHECK(install_incoming_dir(d_games + "\\") == d_incoming,
        "trailing separator does not duplicate path separators");
  CHECK(install_incoming_dir("/tmp/tiramisu/games") == "/tmp/tiramisu/incoming",
        "POSIX games root stages in sibling incoming directory");
  CHECK(install_incoming_dir("D:\\Games\\Custom") == "D:\\Games\\Custom-incoming",
        "custom root gets a deterministic sibling staging directory");
  CHECK(install_incoming_dir("").empty(),
        "empty games root has no incoming directory");

  // --- Root selection: D: Dev Drive when selected, U: LocalState fallback ---
  {
    const auto paths = choose_install_storage(local_state, d_games);
    CHECK(paths.games_dir == d_games,
          "selected internal Dev Drive is used as the install root");
    CHECK(paths.incoming_dir == d_incoming,
          "selected internal Dev Drive derives D: staging");
    CHECK(paths.label.find("D:") != std::string::npos &&
              paths.label.find("Dev Drive") != std::string::npos,
          "internal Dev Drive label names D: Dev Drive");
  }
  {
    const auto paths = choose_install_storage(local_state, "");
    CHECK(paths.games_dir == u_games,
          "no selected root falls back to LocalState\\games");
    CHECK(paths.incoming_dir == u_incoming,
          "LocalState fallback stages in LocalState\\incoming");
    CHECK(paths.label.find("U:") != std::string::npos,
          "LocalState label names the U: volume");
  }
  {
    const auto paths = choose_install_storage(local_state, "relative\\games");
    CHECK(paths.games_dir == u_games,
          "invalid relative selected root falls back to LocalState\\games");
  }
  {
    const auto paths = choose_install_storage(local_state, "D:\\..\\escape");
    CHECK(paths.games_dir == u_games,
          "traversal selected root falls back to LocalState\\games");
  }

  // --- Textual install-root validation ---
  {
    std::string why;
    CHECK(validate_install_root(d_games, &why),
          "D:\\DevelopmentFiles\\TiramisuGames is a valid install root");
    CHECK(validate_install_root("D:/DevelopmentFiles/TiramisuGames", &why),
          "forward-slash drive path is accepted");
    CHECK(validate_install_root("\\\\server\\share\\games", &why),
          "UNC path is accepted");
    CHECK(validate_install_root("/tmp/tiramisu/games", &why),
          "POSIX absolute path is accepted for the Linux gate");
    CHECK(!validate_install_root("", &why) && !why.empty(),
          "empty root is rejected with a reason");
    CHECK(!validate_install_root("games", &why) && !why.empty(),
          "relative root is rejected");
    CHECK(!validate_install_root("D:games", &why) && !why.empty(),
          "drive-relative root is rejected");
    CHECK(!validate_install_root("D:\\DevelopmentFiles\\..\\Windows", &why) &&
              !why.empty(),
          "traversal in root is rejected");
    CHECK(!validate_install_root("/tmp/../games", &why) && !why.empty(),
          "POSIX traversal in root is rejected");
    CHECK(!validate_install_root("D:\\Games\nEvil", &why) && !why.empty(),
          "control character in root is rejected");
  }

  // --- Destination validation (game name + containment under root) ---
  {
    std::string dest, why;
    CHECK(validate_install_destination(d_games, "Celeste", &dest, &why) &&
              dest == d_games + "\\Celeste",
          "valid game name resolves under the D: games root");
    CHECK(validate_install_destination(d_games + "\\", "Celeste", &dest, &why) &&
              dest == d_games + "\\Celeste",
          "root trailing separator is normalized in destination");
    CHECK(validate_install_destination("/tmp/games", "Celeste", &dest, &why) &&
              dest == "/tmp/games/Celeste",
          "destination keeps POSIX separator style");
    CHECK(validate_install_destination("D:/Games", "Celeste", &dest, &why) &&
              dest == "D:/Games/Celeste",
          "destination keeps forward-slash drive style");
    CHECK(validate_install_destination(d_games, "Game v1.2", &dest, &why),
          "spaces and interior dots are valid in game names");
    CHECK(!validate_install_destination(d_games, "", &dest, &why) && !why.empty(),
          "empty game name rejected");
    CHECK(!validate_install_destination(d_games, ".", &dest, &why),
          "single-dot game name rejected");
    CHECK(!validate_install_destination(d_games, "..", &dest, &why),
          "dot-dot game name rejected");
    CHECK(!validate_install_destination(d_games, "a/b", &dest, &why),
          "forward-slash separator in game name rejected");
    CHECK(!validate_install_destination(d_games, "a\\b", &dest, &why),
          "backslash separator in game name rejected");
    CHECK(!validate_install_destination(d_games, "C:game", &dest, &why),
          "drive colon in game name rejected");
    CHECK(!validate_install_destination(d_games, "bad*name", &dest, &why),
          "reserved wildcard in game name rejected");
    CHECK(!validate_install_destination(d_games, "bad?name", &dest, &why),
          "reserved question mark in game name rejected");
    CHECK(!validate_install_destination(d_games, "trail.", &dest, &why),
          "trailing dot in game name rejected");
    CHECK(!validate_install_destination(d_games, "trail ", &dest, &why),
          "trailing space in game name rejected");
    CHECK(!validate_install_destination(d_games, std::string("bad\nname"), &dest, &why),
          "control character in game name rejected");
    CHECK(!validate_install_destination("D:\\..\\Windows", "Celeste", &dest, &why),
          "invalid root rejects destination even with a valid name");
  }

  // --- Space budget validation ---
  CHECK(install_space_sufficient(0, 0), "zero-byte install fits zero free");
  CHECK(install_space_sufficient(100, 100), "exact-size install fits exactly");
  CHECK(!install_space_sufficient(101, 100), "oversized install is rejected");
  CHECK(install_space_sufficient(UINT64_MAX, UINT64_MAX),
        "uint64 max space comparison does not overflow");

  // --- Labels ---
  CHECK(install_target_label(d_games) == "Internal D: (Dev Drive)",
        "D: root label identifies internal Dev Drive");
  CHECK(install_target_label(u_games) == "Internal U:",
        "U: root label identifies internal LocalState volume");
  CHECK(install_target_label("") == "Internal storage",
        "empty root label is generic internal storage");

  printf("test_install_target: %d passed, %d failed\n", g_pass, g_fail);
  return g_fail ? 1 : 0;
}
