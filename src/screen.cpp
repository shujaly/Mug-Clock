#include "screen.h"
#include <emmintrin.h>

bool copyScreen(const RECT& part, Image& out) {
    const int w = part.right - part.left, h = part.bottom - part.top;
    if (w <= 0 || h <= 0 || ((out.w != w || out.h != h) && !out.make(w, h))) return false;
    const HDC screen = GetDC(nullptr);
    if (!screen) return false;
    const bool done = BitBlt(out.dc, 0, 0, w, h, screen, part.left, part.top, SRCCOPY) != FALSE;
    GdiFlush();
    ReleaseDC(nullptr, screen);
    return done;
}

namespace {
// All in parts of the picture's height, as what the game writes is as large on a wide screen as on a narrow one. The smaller its
// "UI scale" is, the closer the names are to the corner; from 70 to 100 % they are all in here.
constexpr float kTop = 0.80f, kTextEnd = 0.93f, kBar = 0.031f;   // the last one is how much of the lower bar is looked at

// The picture between the bars is twice as wide as high.
int barHeight(const RECT& game) { return std::max(0, static_cast<int>(game.bottom - game.top - (game.right - game.left) / 2) / 2); }

RECT part(const RECT& game, float left, float top, float right, float bottom) {
    const float h = static_cast<float>(game.bottom - game.top);
    RECT r{game.left + std::lround(left * h), game.top + std::lround(top * h), game.left + std::lround(right * h), game.top + std::lround(bottom * h)};
    r.left = std::max(r.left, game.left);
    r.right = std::min(r.right, game.right);
    return r;
}

int brightest(uint32_t p) { return std::max({static_cast<int>(p & 255), static_cast<int>((p >> 8) & 255), static_cast<int>((p >> 16) & 255)}); }

// The line under the map's name. How far it is from the corner says how large the letters are.
bool lineIn(const Image& part, int screen, int edge) {
    constexpr float kUp = 0.1368f, kLong = 0.5f;   // from the bottom of the screen, and its length
    const int off = std::max(3, screen / 240), bottom = screen - std::lround(kTop * screen);
    for (int y = std::max(off, bottom - static_cast<int>(kUp * 1.04f * screen)); y < std::min(edge - off, bottom - static_cast<int>(kUp * 0.66f * screen)); ++y) {
        const float scale = (bottom - y) / (kUp * screen);
        const int from = std::max(0, static_cast<int>((0.0838f * scale - 0.045f) * screen)), to = std::min(part.w, from + static_cast<int>(kLong * scale * screen));
        int over = 0, all = 0;
        for (int x = from; x < to; x += 4, ++all)
            over += brightest(part.row(y)[x]) > std::max(brightest(part.row(y - off)[x]), brightest(part.row(y + off)[x])) + 14;
        if (all && over * 5 > all * 4) return true;
    }
    return false;
}
}  // namespace

RECT openingPart(const RECT& game) {
    return part(game, 0.045f, kTop, 0.95f, std::clamp(1 - static_cast<float>(barHeight(game)) / (game.bottom - game.top) + kBar, kTextEnd, 1.f));
}

int textEnd(const RECT& game) { return static_cast<int>(std::lround((kTextEnd - kTop) * (game.bottom - game.top))); }

RECT detailsPart(const RECT& game) {
    const float middle = (game.right - game.left) / 2.f / (game.bottom - game.top);
    return part(game, middle - 0.33f, kTop, middle + 0.33f, kTextEnd);
}

bool isOpening(const Image& part, const RECT& game) {
    const int screen = game.bottom - game.top, bar = barHeight(game);
    const int edge = screen - bar - std::lround(kTop * screen);           // the bar's first row in `part`
    const int room = std::max(3, screen / 110);
    if (bar < room || edge < room || edge + room > part.h) return false;
    // the bar is as good as black, and the same everywhere
    int from = 255, to = 0, sum = 0, n = 0;
    for (int y = edge + 2; y < part.h; y += 2)
        for (int x = 0; x < part.w; x += 3) {
            const int v = brightest(part.row(y)[x]);
            from = std::min(from, v);
            to = std::max(to, v);
            sum += v;
            ++n;
        }
    if (!n || to > 60 || to - from > 14) return false;
    // and the picture begins right above it
    const int black = sum / n;
    int lit = 0, all = 0;
    for (int x = 0; x < part.w; x += 3, ++all) {
        int most = 0;
        for (int y = edge - room; y < edge - 1; ++y) most = std::max(most, brightest(part.row(y)[x]));
        lit += most > black + 8;
    }
    return lit * 5 > all || lineIn(part, screen, edge);
}

bool isBlack(const Image& part) {
    for (int y = 0; y < part.h; y += 2)
        for (int x = 0; x < part.w; x += 2)
            if (brightest(part.row(y)[x]) > 12) return false;
    return part.w > 0;
}

namespace {
template <bool Least>
void merge(uint8_t* to, const uint8_t* with, int n) {
    int i = 0;
    for (; i + 16 <= n; i += 16) {
        const __m128i a = _mm_loadu_si128(reinterpret_cast<const __m128i*>(to + i)), b = _mm_loadu_si128(reinterpret_cast<const __m128i*>(with + i));
        _mm_storeu_si128(reinterpret_cast<__m128i*>(to + i), Least ? _mm_min_epu8(a, b) : _mm_max_epu8(a, b));
    }
    for (; i < n; ++i) to[i] = Least ? std::min(to[i], with[i]) : std::max(to[i], with[i]);
}

// The least or the greatest value in a rectangle around each pixel, `across` and `down` to either side. The rectangle grows by
// doubling, so that its size hardly matters.
template <bool Least>
void around(const Grey& in, Grey& out, int across, int down, Grey& work) {
    const int w = in.w, h = in.h, wide = w + 2 * across, high = h + 2 * down;
    work.make(wide + 16, high);
    for (int y = 0; y < h; ++y) {
        uint8_t* to = work.row(y + down);
        const uint8_t* from = in.row(y);
        std::fill_n(to, across, from[0]);
        std::copy_n(from, w, to + across);
        std::fill_n(to + across + w, across + 16, from[w - 1]);
        int span = 1;
        for (; span * 2 <= 2 * across + 1; span *= 2) merge<Least>(to, to + span, wide - span);
        merge<Least>(to, to + 2 * across + 1 - span, w);
    }
    for (int y = 0; y < down; ++y) {
        std::copy_n(work.row(down), w, work.row(y));
        std::copy_n(work.row(down + h - 1), w, work.row(down + h + y));
    }
    int span = 1;
    for (; span * 2 <= 2 * down + 1; span *= 2)
        for (int y = 0; y + span < high; ++y) merge<Least>(work.row(y), work.row(y + span), w);
    out.make(w, h);
    for (int y = 0; y < h; ++y) {
        merge<Least>(work.row(y), work.row(y + 2 * down + 1 - span), w);
        std::copy_n(work.row(y), w, out.row(y));
    }
}
}  // namespace

void Letters::add(const Image& part, int end) {
    const int w = part.w, h = std::clamp(end, 1, part.h);
    if (kept_[0].w != w || kept_[0].h != h) looks_ = 0;
    // white and grey letters stay bright where all three colours count, and coloured scenery goes dark
    Grey& now = kept_[looks_++ % kKept];
    now.make(w, h);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            const uint32_t p = part.row(y)[x];
            now.row(y)[x] = static_cast<uint8_t>(std::min({p & 255, (p >> 8) & 255, (p >> 16) & 255}));
        }
}

bool Letters::draw(int looks, int screen, Grey& out) {
    if (looks < 1 || looks > kKept || looks_ < looks) return false;
    least_ = kept_[(looks_ - 1) % kKept];
    const int w = least_.w, h = least_.h;
    for (int i = 2; i <= looks; ++i) merge<true>(least_.px.data(), kept_[(looks_ - i) % kKept].px.data(), w * h);

    // Everything thicker than a stroke is ground: what is left after its lightest spots were eaten away and grown back. The long
    // line between the names goes the same way.
    const int stroke = std::max(2, screen / 200), letter = std::max(8, screen / 40);
    around<true>(least_, ground_, stroke, stroke, work_);
    around<false>(ground_, ground_, stroke, stroke, work_);
    around<true>(least_, edge_, letter, 0, work_);
    around<false>(edge_, edge_, letter, 0, work_);
    merge<false>(ground_.px.data(), edge_.px.data(), w * h);
    for (int i = 0; i < w * h; ++i) least_.px[i] = static_cast<uint8_t>(std::max(0, least_.px[i] - ground_.px[i]));
    // all of them equally strong, next to the strongest nearby
    around<false>(least_, edge_, letter, letter / 2, work_);
    out.make(w, h);
    for (int i = 0; i < w * h; ++i) {
        const int most = std::max<int>(edge_.px[i], 50);
        out.px[i] = static_cast<uint8_t>(255 - std::clamp((least_.px[i] * 100 / most - 32) * 255 / 40, 0, 255));
    }
    return true;
}
