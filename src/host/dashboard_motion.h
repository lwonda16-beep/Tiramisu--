#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace longan::motion {
// Values are persistent IDs. Append new entries after the existing effects.
enum Background {
  classic,
  aurora,
  silk,
  hyperspeed,
  threads,
  orb,
  lightning,
  ether,
  veil,
  chrome,
  glitch,
  particles,
  pixels,
  grid,
  mesh,
  noise,
  metal,
  waves,
  prism,
  dither,
  vortex,
  background_count
};
enum Interaction {
  magnetic,
  spotlight,
  tilt,
  glare,
  border,
  elastic,
  dock,
  dissolve,
  blur,
  shiny,
  glitch_text,
  gradient_text,
  count_up,
  fluid_tabs,
  stagger,
  morph,
  scrolling,
  ripple,
  focus_glow,
  glass,
  interaction_count
};
inline constexpr const wchar_t* backgrounds[] = {
    L"经典主页", L"流动极光",    L"丝绸律动",
    L"极速穿梭",        L"丝线",        L"等离子球",
    L"闪电",         L"流动以太",   L"暗幕",
    L"幻彩铬金", L"数字故障", L"粒子场",
    L"像素流",    L"无限网格",  L"网状渐变",
    L"噪点场",       L"液态金属",   L"能量波",
    L"棱镜变幻",       L"抖动动画",  L"旋涡"};
inline constexpr const wchar_t* interactions[] = {
    L"磁吸按钮",    L"聚光卡片",    L"倾斜卡片",       L"悬停眩光",
    L"动态边框",     L"弹性导航", L"图标放大", L"像素切换",
    L"模糊渐显",         L"闪亮文字",         L"故障文字",        L"渐变文字",
    L"数字递增", L"流畅标签",         L"卡片依次出现",    L"面板变形",
    L"惯性滚动",   L"选择波纹",   L"焦点发光",         L"动态玻璃"};
static_assert(std::size(backgrounds) == background_count &&
              std::size(interactions) == interaction_count);
inline constexpr const wchar_t* palettes[] = {L"主界面色调", L"月光石", L"冰川",
                                              L"幻彩",       L"余烬",     L"翠绿",
                                              L"艺术调色板"};
struct Config {
  int effect = classic, palette = 6, speed = 100, intensity = 85, glow = 45, distortion = 50,
      frequency = 100, density = 1024, pixel = 7, reverse = 0, reactive = 1, fps = 30, quality = 1,
      reduced = 0, spring = 12, damping = 85, flags = 0, adaptive = 1, theme = -1, lowTint = 0,
      highTint = 0;
  bool operator==(const Config&) const = default;
};
struct Field {
  int Config::* member;
  int lo, hi, step;
  const wchar_t* label;
};
inline constexpr Field fields[] = {
    {&Config::effect, 0, background_count - 1, 1, L"背景"},
    {&Config::palette, 0, 6, 1, L"配色"},
    {&Config::speed, 10, 200, 10, L"速度 (%)"},
    {&Config::intensity, 0, 100, 5, L"强度 (%)"},
    {&Config::glow, 0, 100, 5, L"辉光 (%)"},
    {&Config::distortion, 0, 100, 5, L"扭曲 (%)"},
    {&Config::frequency, 40, 200, 10, L"空间频率 (%)"},
    {&Config::density, 128, 4096, 128, L"粒子数量"},
    {&Config::pixel, 2, 24, 1, L"像素大小"},
    {&Config::reverse, 0, 1, 1, L"反向播放"},
    {&Config::reactive, 0, 1, 1, L"响应输入"},
    {&Config::fps, 15, 60, 15, L"背景帧率"},
    {&Config::quality, 0, 2, 1, L"渲染质量"},
    {&Config::reduced, 0, 1, 1, L"减少动态效果"},
    {&Config::spring, 5, 24, 1, L"弹簧频率"},
    {&Config::damping, 50, 100, 5, L"弹簧阻尼 (%)"},
    {&Config::flags, 0, (1 << interaction_count) - 1, 1, L"交互"},
    {&Config::adaptive, 0, 1, 1, L"自适应画质"},
    {&Config::theme, -1, 12, 1, L"主界面主题"},
    {&Config::lowTint, 0, 8, 1, L"阴影颜色"},
    {&Config::highTint, 0, 8, 1, L"高光颜色"}};
inline void validate(Config& c) {
  for (auto& f : fields) c.*f.member = std::clamp(c.*f.member, f.lo, f.hi);
}
struct Session {
  Config applied, draft;
  bool editing = false;
  void begin() {
    draft = applied;
    editing = true;
  }
  void cancel() { editing = false; }
  const Config& current() const { return editing ? draft : applied; }
};
inline Session session;
inline int theme_index(int base) {
  return session.current().theme < 0 ? base : session.current().theme;
}
inline bool system_reduced = false;
inline bool reduced() { return system_reduced || session.current().reduced; }
inline bool enabled(Interaction id) {
  const auto& c = session.current();
  return !reduced() && (c.flags & (1 << id));
}
struct Spring {
  float pos = 0, velocity = 0;
  void step(float target, float dt, const Config& c) {
    dt = std::clamp(dt, 0.f, 0.05f);
    const int steps = std::max(1, int(std::ceil(dt * 120)));
    const float h = dt / steps, w = float(c.spring);
    for (int i = 0; i < steps; ++i) {
      velocity += ((target - pos) * w * w - 2 * w * (float(c.damping) / 100) * velocity) * h;
      pos += velocity * h;
    }
  }
};
inline float pointer_x = .5f, pointer_y = .5f, delta = .016f;
inline bool focused = true;
inline int gallery_page = -1;
inline int gallery_start(int selected) { return 1 + 5 * ((std::max(1, selected) - 1) / 5); }
}  // namespace longan::motion
