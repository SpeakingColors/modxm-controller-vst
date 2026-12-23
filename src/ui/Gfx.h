// The drawing surface the window is painted on. The plugin draws with JUCE, the browser mockup with an HTML canvas; the window code is the same.
#pragma once
#include <cstdint>
#include <string>
#include <vector>
namespace mx
{
struct Rect
{
    float x = 0, y = 0, w = 0, h = 0;
    bool has(float px, float py) const { return px >= x && py >= y && px < x + w && py < y + h; }
    Rect in(float d) const { return { x + d, y + d, w - 2 * d, h - 2 * d }; } Rect in(float dx, float dy) const { return { x + dx, y + dy, w - 2 * dx, h - 2 * dy }; }
    float r() const { return x + w; } float b() const { return y + h; } float cx() const { return x + w / 2; } float cy() const { return y + h / 2; }
    Rect left(float n) { Rect o { x, y, n, h }; x += n; w -= n; return o; } Rect top(float n) { Rect o { x, y, w, n }; y += n; h -= n; return o; } Rect right(float n) { w -= n; return { x + w, y, n, h }; } Rect bottom(float n) { h -= n; return { x, y + h, w, n }; }
};
using Col = uint32_t;   // 0xAARRGGBB
inline Col alpha(Col c, float a) { return (c & 0xFFFFFF) | uint32_t(float(c >> 24) * a) << 24; }
struct Pt { float x, y; };
enum class Al { L, C, R };
struct Gfx
{
    virtual ~Gfx() = default;
    virtual void fill(const Rect&, Col, float radius = 0) = 0;
    virtual void grad(const Rect&, Col a, Col b, bool across, float radius = 0) = 0;
    virtual void frame(const Rect&, Col, float width = 1, float radius = 0) = 0;
    virtual void line(float x1, float y1, float x2, float y2, Col, float width = 1) = 0;
    virtual void path(const std::vector<Pt>&, Col, float width, bool closedFill = false, Col fillTo = 0) = 0;   // closedFill: filled; fillTo: second colour, top to bottom
    virtual void arc(float cx, float cy, float r, float from, float to, Col, float width) = 0;   // radians, 0 = up, clockwise
    virtual void circle(float cx, float cy, float r, Col) = 0;
    virtual void text(const std::string&, const Rect&, Col, float size, Al = Al::C, int weight = 1) = 0;   // weight 0 normal, 1 medium, 2 bold; one line, cut with dots
    virtual float width(const std::string&, float size, int weight = 1) = 0;
    virtual void push(const Rect& clip) = 0; virtual void pop() = 0;
    virtual void picture(int id, const Rect&) = 0;   // 0, 1: wood cheeks; 2: cat head
};
}
