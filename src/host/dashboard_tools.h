#pragma once
#include <cstddef>
namespace longan {
enum class tool_action {
  transfer, backup, support, rescan, usb, folder, mods, covers, find,
  stick, keyboard, typing, storage, runtime, sound, logs, stats, stream
};
struct tool_entry {
  tool_action action;
  int icon;
  const wchar_t *title, *description;
  const char* route = nullptr;
};
// The visual order, command binding and LAN routes share a single source.
inline constexpr tool_entry tool_catalog[] = {
  {tool_action::transfer,15,L"文件传输",L"从同一网络内的手机或电脑发送游戏和图片。","/"},
  {tool_action::backup,23,L"备份存档",L"扫码下载含存档、配置和设置的 ZIP，请妥善保管。","/api/backup-saves"},
  {tool_action::support,24,L"诊断包",L"扫码下载日志和设置。分享前请检查压缩包内容。","/api/debug-bundle"},
  {tool_action::rescan,8,L"扫描游戏库",L"检查内部存储和已连接的 USB 设备上的新游戏。"},
  {tool_action::usb,25,L"浏览 USB",L"查看外接存储设备中的游戏和文件夹。"},
  {tool_action::folder,19,L"添加文件夹",L"使用 Xbox 文件选择器选择文件夹。"},
  {tool_action::mods,5,L"游戏模组",L"选择游戏后管理配置及各个模组。"},
  {tool_action::covers,9,L"刷新图片",L"重建图片队列并查找缺失的封面。"},
  {tool_action::find,20,L"查找游戏",L"搜索游戏名称、选择合集或为游戏库排序。"},
  {tool_action::stick,0,L"摇杆指针",L"用右摇杆移动指针。按 R3 或 F1 切回。"},
  {tool_action::keyboard,11,L"键盘指针",L"用方向键或数字小键盘移动指针。按 F8 切回。"},
  {tool_action::typing,12,L"Xbox 键盘",L"调出系统键盘。部分主机需要先选中输入框。"},
  {tool_action::storage,13,L"系统信息",L"刷新本机硬件和存储信息。"},
  {tool_action::runtime,10,L"运行测试",L"运行内置测试程序，检查游戏加载器。"},
  {tool_action::sound,3,L"音频测试",L"通过主界面混音器依次测试左右声道。"},
  {tool_action::logs,21,L"主机日志",L"查看最近的运行消息。在帮助与反馈中调整行数。"},
  {tool_action::stats,18,L"游玩记录",L"查看已安装游戏的游玩时长、次数和最常游玩的游戏。"},
  {tool_action::stream,22,L"观看串流",L"先在显示设置中启用局域网串流，再扫码观看下一场游戏。","/stream"}
};
inline constexpr int tool_count = sizeof(tool_catalog)/sizeof(tool_catalog[0]);
inline constexpr int tool_columns = 3;
constexpr int tool_index(tool_action action) {
  for (int i=0;i<tool_count;++i) if (tool_catalog[i].action==action) return i;
  return -1;
}
static_assert(tool_count==tool_columns*6);
}
