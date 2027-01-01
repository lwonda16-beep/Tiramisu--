#pragma once
#include <string>
#include <string_view>

namespace longan {
// Keep original diagnostics in exported logs and persisted launch records.
// Interpolate only the subject, preserving the exact DLL or function name.
inline std::string launch_message_zh(std::string_view message) {
  struct entry { std::string_view before, after, prefix, suffix; };
  static constexpr entry lines[] = {
    {"The game took the whole app down.", "", "游戏导致整个应用退出。", ""},
    {"The game requires a fixed memory address that was unavailable.", "", "游戏需要的固定内存地址不可用。", ""},
    {"A section of the executable extends outside the file or its mapped image.", "", "可执行文件的某个区段超出文件或映像范围。", ""},
    {"The 32-bit engine stopped at a call it could not handle.", "", "32 位引擎遇到不支持的调用，已停止。", ""},
    {"The 32-bit engine stopped while executing game code.", "", "32 位引擎在执行游戏代码时停止。", ""},
    {"Tiramisu stopped while loading the executable. The game did not start.", "", "Tiramisu 在加载可执行文件时停止，游戏未启动。", ""},
    {"The game exited (127) because a required DLL could not be loaded: ", ".", "无法加载必需的 DLL，游戏退出（127）：", "。"},
    {"The game exited (127) because a required function is missing: ", ".", "缺少必需的函数，游戏退出（127）：", "。"},
    {"The game exited (127) because a required module was not loaded: ", ".", "必需的模块未加载，游戏退出（127）：", "。"},
    {"The game exited (127) after calling an unimplemented API: ", ".", "游戏调用了尚未实现的 API，已退出（127）：", "。"},
    {"The game exited with code 127: ", ".", "游戏退出，代码 127：", "。"},
    {"The game exited with code 127. The code alone cannot identify a missing file or function.", "", "游戏退出，代码 127。仅凭此代码无法确定缺少哪个文件或函数。", ""},
    {"The game crashed while accessing memory.", "", "游戏访问内存时崩溃。", ""},
    {"The game divided by zero.", "", "游戏发生除零错误。", ""},
    {"Unknown failure — see the log.", "", "未知故障，请查看日志。", ""},
    {"Safe mode didn't fix this crash. The per-game log has this title's lines only.", "", "安全模式未能解决崩溃。单个游戏的日志仅包含该游戏的记录。", ""},
    {"This game crashed the same way repeatedly. Retry in safe mode (TFX and mods off, default profile).", "", "游戏多次因相同问题崩溃。请用安全模式重试，将关闭 TFX 和模组并使用默认配置。", ""},
    {"Retry. If the app closes again, check that the game is supported.", "", "请重试。若应用再次退出，请确认是否支持该游戏。", ""},
    {"Keep the launch log. The loader could not move this executable to another address.", "", "请保留启动日志。加载器无法将此可执行文件移至其他地址。", ""},
    {"Verify the installation against your original files before retrying.", "", "请对照原始文件检查安装是否完整，然后重试。", ""},
    {"Keep the log with the 32-bit stop details and instruction address.", "", "请保留含 32 位引擎停止详情和指令地址的日志。", ""},
    {"Save this attempt’s Tiramisu log before trying again.", "", "重试前请先保存本次运行的 Tiramisu 日志。", ""},
    {"Install or verify the Visual C++ runtime depot for ", " and check the per-game log.", "请安装或检查 ", " 所需的 Visual C++ 运行库，并查看该游戏的日志。"},
    {"Verify that ", " is present in the game folder and check the per-game log.", "请确认游戏目录中存在 ", "，并查看该游戏的日志。"},
    {"This game needs an unimplemented Windows export (", "). Keep the per-game log for a compatibility report.", "游戏依赖尚未实现的 Windows 导出函数（", "）。请保留游戏日志以反馈兼容性问题。"},
    {"Check that all game files and ", " are present, then review the per-game log.", "请确认所有游戏文件及 ", " 均存在，再查看该游戏的日志。"},
    {"This game called an unimplemented API (", "). Keep the per-game log for a compatibility report.", "游戏调用了尚未实现的 API（", "）。请保留游戏日志以反馈兼容性问题。"},
    {"Read the per-game log for the full message before retrying.", "", "重试前请查看该游戏的日志，了解完整信息。", ""},
    {"Retry. If it stops again, check that the game is supported and read the log.", "", "请重试。若再次停止，请检查游戏兼容性并查看日志。", ""},
    {"Retry. If it keeps crashing, the game is not supported yet.", "", "请重试。若仍然崩溃，可能暂不支持这款游戏。", ""},
    {"Retry, and check that the game is supported. The log names the last thing it asked for.", "", "请重试并检查游戏兼容性。日志会显示最后一项请求。", ""},
    {"Supported — it has booted clean before, this crash looks like a one-off.", "", "支持此游戏。此前曾正常启动，本次可能是偶发崩溃。", ""},
    {"Supported — the preflight says it should boot and this crash is new.", "", "支持此游戏。启动前检查通过，首次出现此类崩溃。", ""},
    {"Not supported — it has crashed this same way before.", "", "暂不支持。此前曾因同样的问题崩溃。", ""},
    {"Not supported — a file it needs isn't here.", "", "暂不支持。缺少必需文件。", ""},
    {"Probably supported — no history yet.", "", "可能支持。尚无运行记录。", ""},
    {"Probably supported — no known blocker, this crash isn't a known pattern.", "", "可能支持。未发现已知障碍，此次崩溃原因未知。", ""},
    {"host stopped before it could report a code", "", "主程序在报告错误代码前已停止", ""},
    {"no code reported", "", "未报告错误代码", ""},
  };
  for (const auto& e : lines) {
    if (e.after.empty()) {
      if (message == e.before) return std::string(e.prefix);
    } else if (message.size() >= e.before.size() + e.after.size() &&
               message.starts_with(e.before) && message.ends_with(e.after)) {
      const auto subject = message.substr(e.before.size(), message.size()-e.before.size()-e.after.size());
      return std::string(e.prefix).append(subject).append(e.suffix);
    }
  }
  if (message.starts_with("code 0x")) return std::string("代码 ").append(message.substr(5));
  return std::string(message);
}
}  // namespace longan
