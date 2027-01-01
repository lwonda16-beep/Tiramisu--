#pragma once
#include "dashboard_motion_store.h"
#include <vector>
namespace longan::motion {
enum class Action { field, toggle, background, cadence, style, save, load, apply, cancel };
struct Row {
  Action action;
  int index;
  const wchar_t* label;
};
struct Editor {
  int tab = 0, cursor = 0;
  static constexpr const wchar_t* tabs[] = {L"背景", L"交互", L"动态效果", L"高级",
                                            L"预设"};
  std::wstring message;
  void open() {
    session.begin();
    tab = 0;
    cursor = session.draft.effect;
    message.clear();
  }
  std::vector<Row> rows() const {
    std::vector<Row> result;
    auto add = [&](int n) { result.push_back({Action::field, n, fields[n].label}); };
    const int e = session.draft.effect;
    if (tab == 0)
      for (int i = 0; i < background_count; i++)
        result.push_back({Action::background, i, backgrounds[i]});
    if (tab == 1)
      for (int i = 0; i < interaction_count; i++)
        result.push_back({Action::toggle, i, interactions[i]});
    if (tab == 2) {
      result.push_back({Action::cadence, 0, L"柔和回弹"});
      result.push_back({Action::cadence, 1, L"快速回弹"});
      if (e != classic) {
        add(2);
        add(9);
      }
      add(14);
      add(15);
      add(13);
    }
    if (tab == 3)
      add(18);
    if (tab == 3 && e != classic) {
      add(1);
      add(19);
      add(20);
      add(3);
      add(4);
      if (e == aurora || e == silk || e == threads || e == orb || e == lightning || e == ether ||
          e == veil || e == chrome || e == glitch || e == particles || e == metal || e == waves ||
          e == prism || e == vortex)
        add(5);
      if (e != particles && e != vortex)
        add(6);
      if (e == particles || e == vortex)
        add(7);
      if (e == pixels || e == dither)
        add(8);
      if (e != pixels && e != dither)
        add(10);
      add(11);
      add(12);
      add(17);
    }
    if (tab == 4) {
      result.push_back({Action::style, 0, L"经典背景"});
      result.push_back({Action::style, 1, L"月光丝绸"});
      result.push_back({Action::style, 2, L"极光玻璃"});
      result.push_back({Action::style, 3, L"幻彩铬金"});
    }
    if (tab == 4)
      for (int i = 1; i <= 3; i++) {
        result.push_back({Action::save, i, L"保存草稿至预设位"});
        result.push_back({Action::load, i, L"预览已保存的预设"});
      }
    result.push_back({Action::apply, 0, L"应用更改"});
    result.push_back({Action::cancel, 0, L"取消"});
    return result;
  }
  int first() const { return std::clamp(cursor - 3, 0, std::max(0, int(rows().size()) - 7)); }
  void select_tab(int n) {
    tab = (n + 5) % 5;
    cursor = 0;
    message.clear();
  }
  void move(int dir) {
    const auto r = rows();
    cursor = std::clamp(cursor + dir, 0, int(r.size()) - 1);
    if (r[cursor].action == Action::background)
      session.draft.effect = r[cursor].index;
  }
  std::wstring value(Row row) const {
    const Config& c = session.draft;
    switch (row.action) {
      case Action::background:
        return row.index == c.effect ? L"正在预览" : L"";
      case Action::toggle:
        return c.flags & (1 << row.index) ? L"开启" : L"关闭";
      case Action::field: {
        const auto& f = fields[row.index];
        int v = c.*f.member;
        if (row.index == 1)
          return palettes[v];
        if (row.index == 18) {
          constexpr const wchar_t* themes[] = {
              L"使用主界面设置", L"香槟金", L"蔚蓝",  L"绯红", L"翡翠绿",
              L"紫罗兰",           L"落日",    L"樱花", L"幽灵白", L"石墨灰", L"圣诞节",
              L"万圣节", L"午夜", L"北极光"};
          return themes[v + 1];
        }
        if (row.index == 19 || row.index == 20) {
          constexpr const wchar_t* tints[] = {L"使用调色板", L"珍珠白",  L"冰川",
                                              L"钴蓝",       L"兰紫", L"玫红",
                                              L"琥珀",        L"碧玉",   L"石墨灰"};
          return tints[v];
        }
        if (row.index == 12) {
          constexpr const wchar_t* q[] = {L"低", L"均衡", L"高"};
          return q[v];
        }
        if (f.hi == 1)
          return v ? L"开启" : L"关闭";
        return std::to_wstring(v);
      }
      case Action::save:
      case Action::load:
        return std::to_wstring(row.index);
      default:
        return L"";
    }
  }
  void activate(int direction, bool explicitPress) {
    auto r = rows();
    auto row = r[std::clamp(cursor, 0, int(r.size()) - 1)];
    auto& c = session.draft;
    switch (row.action) {
      case Action::background:
        c.effect = row.index;
        break;
      case Action::toggle:
        c.flags ^= 1 << row.index;
        break;
      case Action::field: {
        const auto& f = fields[row.index];
        int& v = c.*f.member;
        v = f.hi == 1 ? !v : std::clamp(v + direction * f.step, f.lo, f.hi);
        break;
      }
      case Action::cadence:
        c.spring = row.index ? 19 : 9;
        c.damping = row.index ? 78 : 97;
        break;
      case Action::style: {
        if (!explicitPress)
          break;
        int reduce = c.reduced;
        c = Config{};
        c.reduced = reduce;
        if (row.index) {
          constexpr int styles[] = {classic, silk, aurora, chrome};
          c.effect = styles[row.index];
          c.flags = (1 << elastic) | (1 << border) | (1 << spotlight) | (1 << focus_glow) |
                    (1 << fluid_tabs) | (1 << glass);
          c.palette = row.index == 1 ? 1 : row.index == 2 ? 5 : 3;
          c.spring = row.index == 2 ? 10 : 14;
        }
        break;
      }
      case Action::save:
        if (explicitPress)
          message = write_config(row.index, c) ? L"已保存预设" : L"无法保存预设";
        break;
      case Action::load:
        if (explicitPress)
          message = read_config(row.index, c) ? L"正在预览已保存的预设"
                                              : L"此位置没有可读取的预设";
        break;
      case Action::apply:
        if (explicitPress) {
          if (write_config(0, c)) {
            session.applied = c;
            session.cancel();
          } else
            message = L"无法保存更改";
        }
        break;
      case Action::cancel:
        if (explicitPress)
          session.cancel();
        break;
    }
  }
};
inline Editor editor;
}  // namespace longan::motion
