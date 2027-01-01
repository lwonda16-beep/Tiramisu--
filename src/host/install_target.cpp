// tiramisu/src/host/install_target.cpp
// Pure install target selection/validation (issue #28). See install_target.h.
#include "install_target.h"

#include <cctype>

namespace longan {
namespace {

bool is_sep(char c) { return c == '\\' || c == '/'; }

char preferred_sep(const std::string& path) {
  size_t back = path.find('\\');
  size_t slash = path.find('/');
  if (back != std::string::npos && (slash == std::string::npos || back < slash))
    return '\\';
  if (slash != std::string::npos) return '/';
#ifdef _WIN32
  return '\\';
#else
  return '/';
#endif
}

std::string trim_trailing_seps(std::string s) {
  while (s.size() > 1 && is_sep(s.back())) {
    // Preserve drive roots ("C:\") and POSIX root ("/").
    if (s.size() == 3 && std::isalpha(static_cast<unsigned char>(s[0])) &&
        s[1] == ':')
      break;
    s.pop_back();
  }
  return s;
}

bool ieq_ascii(const std::string& a, const std::string& b) {
  if (a.size() != b.size()) return false;
  for (size_t i = 0; i < a.size(); ++i) {
    if (std::tolower(static_cast<unsigned char>(a[i])) !=
        std::tolower(static_cast<unsigned char>(b[i])))
      return false;
  }
  return true;
}

bool set_reason(std::string* out, const char* reason) {
  if (out) *out = reason;
  return false;
}

bool is_absolute_root(const std::string& root) {
  if (root.empty()) return false;
  // Drive-qualified absolute path: C:\... or D:/...
  if (root.size() >= 3 && std::isalpha(static_cast<unsigned char>(root[0])) &&
      root[1] == ':' && is_sep(root[2]))
    return true;
  // UNC path: \\server\share or //server/share
  if (root.size() >= 3 && is_sep(root[0]) && is_sep(root[1]) && !is_sep(root[2]))
    return true;
  // POSIX absolute path (Linux offline gate / tests).
  if (root[0] == '/') return true;
  return false;
}

std::string join_path(const std::string& base, const char* leaf) {
  if (base.empty()) return std::string(leaf);
  std::string out = base;
  while (out.size() > 1 && is_sep(out.back())) {
    if (out.size() == 3 && std::isalpha(static_cast<unsigned char>(out[0])) &&
        out[1] == ':')
      break;
    out.pop_back();
  }
  if (!out.empty() && !is_sep(out.back())) out.push_back(preferred_sep(out));
  out += leaf;
  return out;
}

}  // namespace

std::string install_incoming_dir(const std::string& games_root) {
  if (games_root.empty()) return {};
  std::string root = trim_trailing_seps(games_root);
  const size_t pos = root.find_last_of("\\/");
  if (pos == std::string::npos) {
    // Relative bare name (not a valid root): keep a deterministic sibling.
    if (ieq_ascii(root, "games")) return "incoming";
    if (ieq_ascii(root, "TiramisuGames")) return "TiramisuIncoming";
    return root + "-incoming";
  }
  const std::string parent = (pos == 0) ? root.substr(0, 1) : root.substr(0, pos);
  const char sep = root[pos];
  const std::string leaf = root.substr(pos + 1);
  if (ieq_ascii(leaf, "games")) {
    if (parent == "/") return "/incoming";
    return parent + sep + "incoming";
  }
  if (ieq_ascii(leaf, "TiramisuGames"))
    return parent + sep + "TiramisuIncoming";
  if (leaf.empty()) return parent + sep + "incoming";
  return parent + sep + leaf + "-incoming";
}

install_storage_paths choose_install_storage(const std::string& local_state,
                                             const std::string& selected_games_root) {
  install_storage_paths out;
  const std::string local_games = join_path(local_state, "games");
  std::string games = selected_games_root;
  if (games.empty() || !validate_install_root(games, nullptr)) games = local_games;
  out.games_dir = games;
  out.incoming_dir = install_incoming_dir(games);
  if (out.incoming_dir.empty()) out.incoming_dir = join_path(local_state, "incoming");
  out.label = install_target_label(games);
  return out;
}

bool validate_install_root(const std::string& games_root, std::string* out_reason) {
  if (games_root.empty()) return set_reason(out_reason, "install path is empty");
  for (unsigned char c : games_root) {
    if (c < 0x20) return set_reason(out_reason, "install path contains a control character");
  }
  if (!is_absolute_root(games_root))
    return set_reason(out_reason, "install path must be absolute (D:\\... or /...)");
  // Reject traversal components anywhere in the path.
  size_t i = 0;
  while (i < games_root.size()) {
    while (i < games_root.size() && is_sep(games_root[i])) ++i;
    const size_t start = i;
    while (i < games_root.size() && !is_sep(games_root[i])) ++i;
    if (i > start) {
      const std::string comp = games_root.substr(start, i - start);
      if (comp == "..") return set_reason(out_reason, "install path contains '..'");
    }
  }
  return true;
}

bool validate_install_destination(const std::string& games_root,
                                  const std::string& game_name,
                                  std::string* out_destination,
                                  std::string* out_reason) {
  if (!validate_install_root(games_root, out_reason)) return false;
  if (game_name.empty()) return set_reason(out_reason, "game name is empty");
  if (game_name == "." || game_name == "..")
    return set_reason(out_reason, "game name is not a folder name");
  if (game_name.size() > 200)
    return set_reason(out_reason, "game name is too long");
  if (game_name.back() == '.' || game_name.back() == ' ')
    return set_reason(out_reason, "game name cannot end with a dot or space");
  for (unsigned char uc : game_name) {
    const char c = static_cast<char>(uc);
    if (uc < 0x20 || c == '/' || c == '\\' || c == ':' || c == '<' || c == '>' ||
        c == '"' || c == '|' || c == '?' || c == '*')
      return set_reason(out_reason, "game name contains a path or reserved character");
  }
  std::string root = trim_trailing_seps(games_root);
  const char sep = preferred_sep(root);
  if (!is_sep(root.back())) root.push_back(sep);
  if (out_destination) *out_destination = root + game_name;
  return true;
}

bool install_space_sufficient(uint64_t needed_bytes, uint64_t free_bytes) {
  return needed_bytes <= free_bytes;
}

std::string install_target_label(const std::string& games_root) {
  if (games_root.empty()) return "Internal storage";
  if (games_root.size() >= 2 && std::isalpha(static_cast<unsigned char>(games_root[0])) &&
      games_root[1] == ':') {
    const char drive =
        static_cast<char>(std::toupper(static_cast<unsigned char>(games_root[0])));
    if (drive == 'D') return "Internal D: (Dev Drive)";
    return std::string("Internal ") + drive + ":";
  }
  return "Internal storage";
}

}  // namespace longan
