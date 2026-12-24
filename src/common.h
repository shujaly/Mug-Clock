#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef UNICODE
#define UNICODE
#endif
#include <windows.h>
#include <windowsx.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

struct Pt { float x = 0, y = 0; };
inline Pt operator+(Pt a, Pt b) { return {a.x + b.x, a.y + b.y}; }
inline Pt operator-(Pt a, Pt b) { return {a.x - b.x, a.y - b.y}; }
inline Pt operator*(Pt a, float s) { return {a.x * s, a.y * s}; }

struct Box {
    float x = 0, y = 0, w = 0, h = 0;
    float right() const { return x + w; }
    float bottom() const { return y + h; }
    float cx() const { return x + w / 2; }
    float cy() const { return y + h / 2; }
    bool has(Pt p) const { return p.x >= x && p.x < right() && p.y >= y && p.y < bottom(); }
    Box in(float by) const { return {x + by, y + by, w - 2 * by, h - 2 * by}; }
};

// Not premultiplied: 0 to 1.
struct Rgba {
    float r = 0, g = 0, b = 0, a = 1;
    Rgba fade(float by) const { return {r, g, b, a * by}; }
};
constexpr Rgba rgb(uint32_t hex, float a = 1) { return {((hex >> 16) & 255) / 255.f, ((hex >> 8) & 255) / 255.f, (hex & 255) / 255.f, a}; }
constexpr Rgba white(float percent) { return {1, 1, 1, percent / 100}; }
constexpr Rgba black(float percent) { return {0, 0, 0, percent / 100}; }
inline Rgba mix(Rgba a, Rgba b, float t) { return {a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t, a.a + (b.a - a.a) * t}; }

std::wstring wide(std::string_view utf8);
std::string narrow(std::wstring_view text);
// The folder the program is in, with a backslash at its end.
const std::wstring& home();
