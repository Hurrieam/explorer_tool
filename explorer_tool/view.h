#pragma once
#include <gdiplus.h>
#include "shell.h"
#pragma comment(lib, "gdiplus.lib")

namespace view {
using namespace Gdiplus;
constexpr int width = 480, height = 360;
constexpr int refresh = 104, about = 105, quit = 106;
struct Control {
    int id, x, y, w, h;
    const wchar_t *title;
    const wchar_t *icon;
};
constexpr Control controls[] = {{101, 28, 184, 424, 46, L"重启资源管理器", L"\uE777"},
                                {102, 28, 242, 206, 42, L"启动", L"\uE768"},
                                {103, 246, 242, 206, 42, L"强制终止", L"\uE71A"},
                                {refresh, 354, 113, 84, 34, L"刷新", L"\uE72C"},
                                {about, 328, 309, 60, 34, L"关于", L""},
                                {quit, 392, 309, 60, 34, L"退出", L""}};

constexpr ARGB ink = 0xff18263e, muted = 0xff52637c, blue = 0xff205bd8;
constexpr ARGB paper = 0xfff5f8fd, white = 0xffffffff, danger = 0xffb4273c;
inline void box(Graphics &g, float x, float y, float w, float h, float r, ARGB color, ARGB edge = 0) {
    GraphicsPath p;
    float d = r * 2;
    p.AddArc(x, y, d, d, 180, 90);
    p.AddArc(x + w - d, y, d, d, 270, 90);
    p.AddArc(x + w - d, y + h - d, d, d, 0, 90);
    p.AddArc(x, y + h - d, d, d, 90, 90);
    p.CloseFigure();
    SolidBrush fill(color);
    g.FillPath(&fill, &p);
    if (edge) {
        Pen line(edge);
        g.DrawPath(&line, &p);
    }
}

inline void label(Graphics &g, const wchar_t *value, float x, float cy, float w, float size, ARGB color,
                  bool bold = false, bool center = false, bool icon = false) {
    Font font(icon ? L"Segoe MDL2 Assets" : L"Microsoft YaHei UI", size,
              bold ? FontStyleBold : FontStyleRegular, UnitPixel);
    StringFormat format;
    format.SetAlignment(center ? StringAlignmentCenter : StringAlignmentNear);
    format.SetLineAlignment(StringAlignmentCenter);
    format.SetFormatFlags(StringFormatFlagsNoWrap);
    format.SetTrimming(StringTrimmingEllipsisCharacter);
    SolidBrush brush(color);
    g.DrawString(value, -1, &font, RectF(x, cy - 18, w, 36), &format, &brush);
}

inline void panel(Graphics &g, shell::Status state, const shell::Result &feedback, bool busy) {
    g.Clear(paper);
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
    // Layered folder with a blue tab.
    box(g, 28, 25, 29, 24, 6, 0xffffad21);
    box(g, 28, 31, 58, 42, 6, 0xffffad21);
    box(g, 33, 36, 48, 22, 3, white);
    box(g, 28, 41, 58, 33, 6, 0xffffd053);
    box(g, 45, 62, 24, 13, 3, 0xff2384ed);
    box(g, 50, 62, 14, 5, 1, 0xffdceeff);
    label(g, L"资源管理器", 102, 36, 320, 24, ink, true);
    label(g, L"Windows Explorer", 103, 65, 320, 14, muted);
    box(g, 28, 96, 424, 68, 12, white, 0xffdce4f0);
    bool running = state.state == shell::State::Running;
    bool unknown = state.state == shell::State::Unknown;
    ARGB tone = busy ? blue : running ? 0xff08795c : unknown ? 0xffa25305 : muted;
    SolidBrush halo(Color((tone & 0xffffff) | 0x1e000000)), dot(tone);
    g.FillEllipse(&halo, 46, 120, 20, 20);
    g.FillEllipse(&dot, 51, 125, 10, 10);
    label(g,
          busy      ? L"操作中"
          : running ? L"运行中"
          : unknown ? L"状态未知"
                    : L"已停止",
          76, 130, 96, 16, tone, true);
    std::wstring detail = unknown   ? L"错误 " + std::to_wstring(state.error)
                          : running ? L"PID  " + std::to_wstring(state.pid)
                                    : L"等待启动";
    if (!busy)
        label(g, detail.c_str(), 175, 130, 165, 14, muted);
    label(g, feedback.message.c_str(), 26, 326, 300, 13, feedback.code ? danger : muted);
}

inline void button(Graphics &g, const Control &c, UINT flags, bool hover) {
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
    bool primary = c.id == 101, stop = c.id == 103, link = c.id >= refresh;
    bool disabled = flags & ODS_DISABLED, down = flags & ODS_SELECTED;
    g.Clear(c.id == refresh ? white : paper);
    ARGB fg = disabled ? 0xff8090a7 : primary ? white : stop ? danger : link ? blue : ink;
    ARGB bg = disabled  ? 0xffe8edf5
              : primary ? (down    ? 0xff163ea0
                           : hover ? 0xff174fc6
                                   : blue)
              : down    ? 0xffdae6fc
              : hover   ? (stop ? 0xffffe9ed : 0xffeaf1ff)
                        : white;
    float w = float(c.w), h = float(c.h);
    if (!link || hover || down)
        box(g, 1, 1, w - 2, h - 2, 8, bg, link || primary || disabled ? 0 : 0xffced9e9);
    float size = primary ? 16.f : link ? 14.f : 15.f;
    float offset = *c.icon ? 24.f : 0.f;
    if (offset)
        label(g, c.icon, (w - size * wcslen(c.title) - offset) / 2 - 2, h / 2, 20, size, fg, false, true,
              true);
    label(g, c.title, offset, h / 2, w - offset, size, fg, primary, true);
    if (flags & ODS_FOCUS)
        box(g, 4, 4, w - 8, h - 8, 5, 0, primary ? white : blue);
}
} // namespace view
