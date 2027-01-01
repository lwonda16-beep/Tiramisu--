#ifndef TIRAMISU_PORTAL_DROP_H
#define TIRAMISU_PORTAL_DROP_H

#include <string>

namespace longan {

// Poll while the launcher is idle. ZIP extraction runs on a background thread.
// Optional games_dir publishes into an explicit internal root (e.g. D:).
void portal_drop_poll(const std::string& local_state, const std::string& drop_dir,
                      const std::string& games_dir = {});

}  // namespace longan

#endif
