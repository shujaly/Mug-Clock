#include "raster.h"
#include <cstring>
#include <numbers>

namespace {
constexpr float kPi = std::numbers::pi_v<float>;

float areaOf(const std::vector<Pt>& p) {
    float a = 0;
    for (size_t i = 0, j = p.size() - 1; i < p.size(); j = i++) a += p[j].x * p[i].y - p[i].x * p[j].y;
    return a / 2;
}

// All pieces of a line have to turn the same way, or they would cancel out where they overlap.
void addTurned(Path& path, std::vector<Pt> piece) {
    if (areaOf(piece) < 0) std::reverse(piece.begin(), piece.end());
    path.add(piece);
}

int stepsFor(float radius, float angle) { return std::clamp(static_cast<int>(std::ceil(std::sqrt(std::max(radius, 0.5f)) * 3.2f * std::abs(angle) / (kPi / 2))), 2, 64); }

void arc(std::vector<Pt>& out, Pt c, float rx, float ry, float from, float to) {
    int n = stepsFor(std::max(rx, ry), to - from);
    for (int i = 0; i <= n; ++i) {
        float a = from + (to - from) * i / n;
        out.push_back({c.x + rx * std::cos(a), c.y + ry * std::sin(a)});
    }
}

std::vector<Pt> roundRect(Box b, float r) {
    r = std::clamp(r, 0.f, std::min(b.w, b.h) / 2);
    if (r <= 0) return {{b.x, b.y}, {b.right(), b.y}, {b.right(), b.bottom()}, {b.x, b.bottom()}};
    std::vector<Pt> p;
    arc(p, {b.x + r, b.y + r}, r, r, kPi, 1.5f * kPi);
    arc(p, {b.right() - r, b.y + r}, r, r, 1.5f * kPi, 2 * kPi);
    arc(p, {b.right() - r, b.bottom() - r}, r, r, 0, 0.5f * kPi);
    arc(p, {b.x + r, b.bottom() - r}, r, r, 0.5f * kPi, kPi);
    return p;
}

// One line of the edge, as the area it covers to its right in every pixel it passes. Summed up along a row this gives how much of
// each pixel is inside.
void edge(std::vector<float>& acc, int w, int h, Pt a, Pt b) {
    if (a.y == b.y) return;
    float turn = 1;
    if (a.y > b.y) { std::swap(a, b); turn = -1; }
    if (b.y <= 0 || a.y >= h) return;
    const float slope = (b.x - a.x) / (b.y - a.y);
    float x = a.x;
    if (a.y < 0) { x -= a.y * slope; a.y = 0; }
    const int last = std::min(h, static_cast<int>(std::ceil(b.y)));
    for (int y = static_cast<int>(a.y); y < last; ++y) {
        float* row = acc.data() + static_cast<size_t>(y) * (w + 2);
        const float dy = std::min<float>(y + 1.f, b.y) - std::max<float>(static_cast<float>(y), a.y);
        const float next = x + slope * dy;
        const float d = dy * turn;
        const float x0 = std::clamp(std::min(x, next), 0.f, static_cast<float>(w));
        const float x1 = std::clamp(std::max(x, next), 0.f, static_cast<float>(w));
        const float first = std::floor(x0);
        const int i0 = static_cast<int>(first);
        const int i1 = static_cast<int>(std::ceil(x1));
        if (i1 <= i0 + 1) {
            const float mid = (x0 + x1) / 2 - first;
            row[i0] += d - d * mid;
            row[i0 + 1] += d * mid;
        } else {
            const float s = 1 / (x1 - x0);
            const float f0 = x0 - first, f1 = x1 - i1 + 1;
            const float a0 = 0.5f * s * (1 - f0) * (1 - f0), am = 0.5f * s * f1 * f1;
            row[i0] += d * a0;
            if (i1 == i0 + 2) {
                row[i0 + 1] += d * (1 - a0 - am);
            } else {
                const float a1 = s * (1.5f - f0);
                row[i0 + 1] += d * (a1 - a0);
                for (int i = i0 + 2; i < i1 - 1; ++i) row[i] += d * s;
                const float a2 = a1 + (i1 - i0 - 3) * s;
                row[i1 - 1] += d * (1 - a2 - am);
            }
            row[i1] += d * am;
        }
        x = next;
    }
}

uint32_t over(uint32_t to, uint32_t r, uint32_t g, uint32_t b, uint32_t a) {
    const uint32_t keep = 255 - a;
    auto part = [&](int shift, uint32_t add) { return std::min<uint32_t>(255, add + (((to >> shift) & 255) * keep + 127) / 255) << shift; };
    return part(24, a) | part(16, r) | part(8, g) | part(0, b);
}
}  // namespace

std::wstring wide(std::string_view s) {
    if (s.empty()) return {};
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
    std::wstring out(n, 0);
    MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), out.data(), n);
    return out;
}

std::string narrow(std::wstring_view s) {
    if (s.empty()) return {};
    const int n = WideCharToMultiByte(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0, nullptr, nullptr);
    std::string out(n, 0);
    WideCharToMultiByte(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), out.data(), n, nullptr, nullptr);
    return out;
}

const std::wstring& home() {
    static const std::wstring folder = [] {
        std::wstring path(32768, 0);
        path.resize(GetModuleFileNameW(nullptr, path.data(), static_cast<DWORD>(path.size())));
        return path.substr(0, path.find_last_of(L'\\') + 1);
    }();
    return folder;
}

// Image

bool Image::make(int width, int height) {
    if (width == w && height == h && px) { clear(); return true; }
    free();
    if (width <= 0 || height <= 0) return false;
    BITMAPINFO info{};
    info.bmiHeader = {sizeof(BITMAPINFOHEADER), width, -height, 1, 32, BI_RGB, 0, 0, 0, 0, 0};
    void* bits = nullptr;
    dc = CreateCompatibleDC(nullptr);
    bitmap_ = CreateDIBSection(dc, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (!bitmap_) { free(); return false; }
    before_ = SelectObject(dc, bitmap_);
    px = static_cast<uint32_t*>(bits);
    w = width;
    h = height;
    return true;
}

void Image::clear() { if (px) std::memset(px, 0, static_cast<size_t>(w) * h * 4); }

void Image::free() {
    if (dc && before_) SelectObject(dc, before_);
    if (bitmap_) DeleteObject(bitmap_);
    if (dc) DeleteDC(dc);
    dc = nullptr;
    bitmap_ = nullptr;
    before_ = nullptr;
    px = nullptr;
    w = h = 0;
}

void Image::swap(Image& o) noexcept {
    std::swap(w, o.w);
    std::swap(h, o.h);
    std::swap(px, o.px);
    std::swap(dc, o.dc);
    std::swap(bitmap_, o.bitmap_);
    std::swap(before_, o.before_);
}

// Path

void Path::add(const Path& other, Pt by) {
    const auto base = static_cast<uint32_t>(pts.size());
    for (Pt p : other.pts) pts.push_back(p + by);
    for (uint32_t e : other.ends) ends.push_back(base + e);
}

Path Path::rect(Box b, float radius) {
    Path p;
    p.add(roundRect(b, radius));
    return p;
}

Path Path::ellipse(Box b) {
    Path p;
    std::vector<Pt> ring;
    arc(ring, {b.cx(), b.cy()}, b.w / 2, b.h / 2, 0, 2 * kPi);
    p.add(ring);
    return p;
}

Path Path::frame(Box b, float radius, float width) {
    Path p = rect(b, radius);
    auto inner = roundRect(b.in(width), std::max(0.f, radius - width));
    std::reverse(inner.begin(), inner.end());
    p.add(inner);
    return p;
}

std::vector<Pt> Path::rounded(const std::vector<Pt>& in, float radius, bool closed) {
    const size_t n = in.size();
    if (n < 3 || radius <= 0) return in;
    std::vector<Pt> out;
    for (size_t i = 0; i < n; ++i) {
        if (!closed && (i == 0 || i == n - 1)) { out.push_back(in[i]); continue; }
        const Pt p = in[i], before = in[(i + n - 1) % n], after = in[(i + 1) % n];
        const Pt u = before - p, v = after - p;
        const float lu = std::hypot(u.x, u.y), lv = std::hypot(v.x, v.y);
        if (lu < 1e-3f || lv < 1e-3f) { out.push_back(p); continue; }
        const float bend = std::acos(std::clamp((u.x * v.x + u.y * v.y) / (lu * lv), -1.f, 1.f));
        if (bend > kPi - 0.01f || bend < 0.01f) { out.push_back(p); continue; }
        // how far from the corner the curve begins, and no further than half-way to the next one
        const float room = std::min(closed || i > 1 ? lu / 2 : lu, closed || i + 2 < n ? lv / 2 : lv);
        const float back = std::min(radius / std::tan(bend / 2), room);
        const Pt a = p + u * (back / lu), b = p + v * (back / lv);
        const int steps = stepsFor(radius, kPi - bend) + 1;
        for (int k = 0; k <= steps; ++k) {
            // for a right angle a curve with this weight is a true arc
            const float t = static_cast<float>(k) / steps, w = std::sin(bend / 2);
            const float c0 = (1 - t) * (1 - t), c1 = 2 * t * (1 - t) * w, c2 = t * t, sum = c0 + c1 + c2;
            out.push_back((a * c0 + p * c1 + b * c2) * (1 / sum));
        }
    }
    return out;
}

Path Path::line(const std::vector<Pt>& points, float width, bool closed, bool roundEnds) {
    Path path;
    const float half = width / 2;
    const size_t n = points.size();
    const size_t count = closed ? n : n - 1;
    if (n < 2) return path;
    for (size_t i = 0; i < count; ++i) {
        const Pt a = points[i], b = points[(i + 1) % n], d = b - a;
        const float len = std::hypot(d.x, d.y);
        if (len < 1e-4f) continue;
        const Pt side{-d.y / len * half, d.x / len * half};
        addTurned(path, {a + side, b + side, b - side, a - side});
        // where two pieces meet there is a wedge open between them
        if (closed || i + 1 < count) {
            const Pt e = points[(i + 2) % n] - b;
            const float next = std::hypot(e.x, e.y);
            if (next < 1e-4f) continue;
            const float turn = (d.x * e.y - d.y * e.x) / (len * next), along = (d.x * e.x + d.y * e.y) / (len * next);
            if (std::abs(turn) < 1e-3f && along > 0) continue;
            const float out = turn > 0 ? -1.f : 1.f;
            const Pt s0 = side * out, s1 = Pt{-e.y / next * half, e.x / next * half} * out;
            const float reach = 1 + along;   // twice the square of the cosine of half the turn
            if (reach > 0.25f) addTurned(path, {b, b + s0, b + (s0 + s1) * (1 / reach), b + s1});
            else addTurned(path, {b, b + s0, b + s1});
        }
    }
    if (roundEnds && !closed) {
        for (Pt end : {points.front(), points.back()}) {
            std::vector<Pt> cap;
            arc(cap, end, half, half, 0, 2 * kPi);
            addTurned(path, cap);
        }
    }
    return path;
}

// Canvas

void Canvas::fill(const Path& path, Rgba colour, Pt at) { cover(path, colour, at, nullptr); }

void Canvas::fade(const Path& path, Rgba colour, float top, float bottom) {
    const float ramp[2] = {top * scale, bottom * scale};
    cover(path, colour, {}, ramp);
}

namespace {
thread_local std::vector<float> acc;   // how much of each pixel is covered, from one to the next
}
void Canvas::rest() { std::vector<float>().swap(acc); }

void Canvas::cover(const Path& path, Rgba c, Pt at, const float* ramp) {
    if (path.empty() || c.a <= 0 || !to.px) return;
    const float k = scale, ox = at.x * scale, oy = at.y * scale;
    float left = 1e9f, top = 1e9f, right = -1e9f, bottom = -1e9f;
    for (Pt p : path.pts) {
        left = std::min(left, p.x);
        right = std::max(right, p.x);
        top = std::min(top, p.y);
        bottom = std::max(bottom, p.y);
    }
    const int x0 = std::max({0, static_cast<int>(std::floor(left * k + ox)), static_cast<int>(std::lround(clip.x * scale))});
    const int y0 = std::max({0, static_cast<int>(std::floor(top * k + oy)), static_cast<int>(std::lround(clip.y * scale))});
    const int x1 = std::min({to.w, static_cast<int>(std::ceil(right * k + ox)), static_cast<int>(std::lround(clip.right() * scale))});
    const int y1 = std::min({to.h, static_cast<int>(std::ceil(bottom * k + oy)), static_cast<int>(std::lround(clip.bottom() * scale))});
    const int w = x1 - x0, h = y1 - y0;
    if (w <= 0 || h <= 0) return;
    acc.assign(static_cast<size_t>(w + 2) * h, 0.f);
    uint32_t begin = 0;
    for (uint32_t end : path.ends) {
        for (uint32_t i = begin, j = end - 1; i < end; j = i++) {
            const Pt a = path.pts[j], b = path.pts[i];
            edge(acc, w, h, {a.x * k + ox - x0, a.y * k + oy - y0}, {b.x * k + ox - x0, b.y * k + oy - y0});
        }
        begin = end;
    }
    for (int y = 0; y < h; ++y) {
        float strength = c.a;
        if (ramp) strength *= std::clamp(1 - (y + y0 + 0.5f - ramp[0]) / (ramp[1] - ramp[0]), 0.f, 1.f);
        const float* in = acc.data() + static_cast<size_t>(y) * (w + 2);
        uint32_t* out = to.row(y + y0) + x0;
        float sum = 0;
        for (int x = 0; x < w; ++x) {
            sum += in[x];
            const float a = std::min(std::abs(sum), 1.f) * strength * 255;
            if (a < 0.5f) continue;
            out[x] = over(out[x], static_cast<uint32_t>(c.r * a + 0.5f), static_cast<uint32_t>(c.g * a + 0.5f), static_cast<uint32_t>(c.b * a + 0.5f), static_cast<uint32_t>(a + 0.5f));
        }
    }
}

void lay(Image& to, const Image& from, int x, int y, float strength) {
    const uint32_t s = static_cast<uint32_t>(std::clamp(strength, 0.f, 1.f) * 256 + 0.5f);
    for (int j = std::max(0, -y); j < std::min(from.h, to.h - y); ++j) {
        const uint32_t* in = from.row(j);
        uint32_t* out = to.row(j + y) + x;
        for (int i = std::max(0, -x); i < std::min(from.w, to.w - x); ++i) {
            const uint32_t p = in[i];
            if (!(p >> 24)) continue;
            auto part = [&](int shift) { return (((p >> shift) & 255) * s) >> 8; };
            out[i] = over(out[i], part(16), part(8), part(0), part(24));
        }
    }
}

void shadow(Image& to, const Image& of, int x, int y, float radius, float strength) {
    // three passes of a plain average come close to a round blur
    const int r = std::max(1, static_cast<int>(std::lround(radius)));
    const int pad = 3 * r, w = of.w + 2 * pad, h = of.h + 2 * pad;
    std::vector<float> a(static_cast<size_t>(w) * h, 0.f), b(a.size());
    for (int j = 0; j < of.h; ++j)
        for (int i = 0; i < of.w; ++i) a[static_cast<size_t>(j + pad) * w + i + pad] = static_cast<float>(of.row(j)[i] >> 24);
    const float share = 1.f / (2 * r + 1);
    for (int pass = 0; pass < 3; ++pass) {
        for (int j = 0; j < h; ++j) {
            const float* in = a.data() + static_cast<size_t>(j) * w;
            float* out = b.data() + static_cast<size_t>(j) * w;
            float sum = 0;
            for (int i = 0; i < std::min(r, w); ++i) sum += in[i];
            for (int i = 0; i < w; ++i) {
                if (i + r < w) sum += in[i + r];
                if (i - r - 1 >= 0) sum -= in[i - r - 1];
                out[i] = sum * share;
            }
        }
        for (int i = 0; i < w; ++i) {
            float sum = 0;
            for (int j = 0; j < std::min(r, h); ++j) sum += b[static_cast<size_t>(j) * w + i];
            for (int j = 0; j < h; ++j) {
                if (j + r < h) sum += b[static_cast<size_t>(j + r) * w + i];
                if (j - r - 1 >= 0) sum -= b[static_cast<size_t>(j - r - 1) * w + i];
                a[static_cast<size_t>(j) * w + i] = sum * share;
            }
        }
    }
    for (int j = 0; j < h; ++j) {
        const int ty = y + j - pad;
        if (ty < 0 || ty >= to.h) continue;
        for (int i = 0; i < w; ++i) {
            const int tx = x + i - pad;
            if (tx < 0 || tx >= to.w) continue;
            const auto dark = static_cast<uint32_t>(std::min(255.f, a[static_cast<size_t>(j) * w + i] * strength) + 0.5f);
            if (dark) to.row(ty)[tx] = over(to.row(ty)[tx], 0, 0, 0, dark);
        }
    }
}
