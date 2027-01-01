// tiramisu/src/host/install_target.h
// Pure install-location selection and target validation shared by the LAN
// transfer server, USB installer, Device Portal drop importer and host boot.
//
// Internal storage on Xbox Dev Mode has two candidate roots:
//   * D:\DevelopmentFiles\TiramisuGames (Developer Scratch, large capacity;
//     issue #21 / #28)
//   * <LocalState>\games (U:, the UWP app storage pool)
// Staging must live on the same volume as the chosen games root, otherwise a
// large game upload/extract fills U: even when D: has plenty of free space.
#ifndef TIRAMISU_INSTALL_TARGET_H
#define TIRAMISU_INSTALL_TARGET_H

#include <cstdint>
#include <string>

namespace longan {

struct install_storage_paths {
  std::string games_dir;
  std::string incoming_dir;
  std::string label;
};

// Return the sibling staging directory on the same volume as games_root:
//   ...\LocalState\games               -> ...\LocalState\incoming
//   D:\DevelopmentFiles\TiramisuGames  -> D:\DevelopmentFiles\TiramisuIncoming
// Separator style of the input path is preserved. Empty input -> empty.
std::string install_incoming_dir(const std::string& games_root);

// Choose the install paths for a launch: selected_games_root when it is a
// valid absolute root, otherwise <local_state>\games. The incoming/staging
// directory is always derived from the final games directory.
install_storage_paths choose_install_storage(const std::string& local_state,
                                             const std::string& selected_games_root);

// Textual validation of an install root. It must be absolute (drive letter +
// separator, UNC, or POSIX root for the Linux gate) and must not contain a
// ".." component or control characters. Does not touch the filesystem.
bool validate_install_root(const std::string& games_root,
                           std::string* out_reason = nullptr);

// Validate a game folder/archive target name (no separators, drive colons,
// reserved Windows characters, trailing dot/space, or dot-dot components) and
// build the destination path under games_root. No filesystem I/O.
bool validate_install_destination(const std::string& games_root,
                                  const std::string& game_name,
                                  std::string* out_destination = nullptr,
                                  std::string* out_reason = nullptr);

// Space budget check used before accepting an install/copy. Pure arithmetic;
// avoids uint64 overflow by comparing directly.
bool install_space_sufficient(uint64_t needed_bytes, uint64_t free_bytes);

// Human-readable target label for toasts and logs ("Internal D: (Dev Drive)",
// "Internal U:", etc.).
std::string install_target_label(const std::string& games_root);

}  // namespace longan

#endif
