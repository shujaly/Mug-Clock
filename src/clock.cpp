#include "clock.h"
#include "picture.h"
#include "text.h"
#include <cstring>
#include <numbers>

namespace {
using text::Align;
using text::Face;

// What the drawings are measured in: a card of the pack is 2440 of these high.
constexpr float kTall = 2440;
constexpr float kMargin = 96, kHead = 292, kFoot = 214;

class Reader {
public:
    Reader(const uint8_t* p, size_t n) : p_(p), end_(p + n) {}
    template <class T> T get() {
        T v{};
        if (p_ + sizeof(T) <= end_) std::memcpy(&v, p_, sizeof(T));
        p_ += sizeof(T);
        return v;
    }
    std::wstring words() {
        const size_t n = get<uint8_t>();
        std::string s;
        if (p_ + n <= end_) s.assign(reinterpret_cast<const char*>(p_), n);
        p_ += n;
        return wide(s);
    }
    std::vector<Pt> points() {
        std::vector<Pt> v(get<uint16_t>());
        for (Pt& p : v) { p.x = get<float>(); p.y = get<float>(); }
        return v;
    }
    bool good() const { return p_ <= end_; }

private:
    const uint8_t* p_;
    const uint8_t* end_;
};

std::vector<Clock> readAll() {
    std::vector<Clock> all;
    const HRSRC found = FindResourceW(nullptr, L"CLOCKS", RT_RCDATA);
    const HGLOBAL loaded = found ? LoadResource(nullptr, found) : nullptr;
    if (!loaded) return all;
    Reader in(static_cast<const uint8_t*>(LockResource(loaded)), SizeofResource(nullptr, found));
    if (in.get<uint32_t>() != 0x324B4C43) return all;
    all.resize(in.get<uint16_t>());
    for (Clock& c : all) {
        c.name = in.words();
        c.realm = in.words();
        c.layout = in.get<uint8_t>();
        c.floors.resize(in.get<uint8_t>());
        for (auto& f : c.floors) {
            f.name = in.words();
            f.edge = in.points();
        }
        c.items.resize(in.get<uint16_t>());
        for (auto& i : c.items) {
            i.kind = static_cast<Clock::Item::Kind>(in.get<uint8_t>());
            i.floor = in.get<int8_t>();
            switch (i.kind) {
            case Clock::Item::Number:
                i.n = in.get<uint8_t>();
                i.x = in.get<float>();
                i.y = in.get<float>();
                i.size = in.get<float>();
                break;
            case Clock::Item::Words:
                i.x = in.get<float>();
                i.y = in.get<float>();
                i.size = in.get<float>();
                i.turn = in.get<float>();
                i.text = in.words();
                break;
            case Clock::Item::Line: {
                const uint8_t flags = in.get<uint8_t>();
                i.closed = flags & 1;
                i.stroke = flags & 2;
                i.filled = flags & 4;
                i.fill = in.get<uint8_t>();
                i.size = in.get<float>();
                i.points = in.points();
                break;
            }
            case Clock::Item::Thing:
                i.n = in.get<uint8_t>();
                i.shape = in.get<uint8_t>();
                i.filled = in.get<uint8_t>();
                i.x = in.get<float>();
                i.y = in.get<float>();
                i.w = in.get<float>();
                i.h = in.get<float>();
                i.turn = in.get<float>();
                i.size = in.get<float>();
                i.text = in.words();
                break;
            }
        }
    }
    if (!in.good()) all.clear();
    return all;
}

enum Thing : uint8_t { Main, Shack, PalletGym, Tower, Wall, Stairs, BasementStairs, Vehicle };

Path turned(Path path, Pt about, float degrees) {
    if (degrees == 0) return path;
    const float a = degrees * std::numbers::pi_v<float> / 180, s = std::sin(a), c = std::cos(a);
    for (Pt& p : path.pts) {
        const Pt d = p - about;
        p = {about.x + d.x * c - d.y * s, about.y + d.x * s + d.y * c};
    }
    return path;
}

struct Paints {
    bool card = false;
    Rgba back, backEdge, map, line, area, nowhere, patch, main, mainInk, shack, faint, faintInk, number, rim, title, quiet, stairs, basement;
    float shadow = 0;
};

Paints paints(const Style& style) {
    const Colour& colour = kColours[std::clamp(style.colour, 0, static_cast<int>(std::size(kColours)) - 1)];
    const bool plain = style.colour == 0;
    const float see = 1 - std::clamp(style.transparency, 0.f, 1.f);   // what lies behind the lines
    const float gone = (1 - see) * (1 - see);                         // lines and numbers have to stay readable for longer
    const float ink = 1 - 0.85f * gone, strong = 1 - 0.7f * gone;
    auto tint = [&](float l, float c, float a) { return fromLch({l, c * colour.strength, colour.hue}, a); };
    const bool glass = style.look == Look::Original;                  // the other one has nothing behind it
    Paints p;
    p.card = glass;
    p.back = (plain ? rgb(0x141518) : tint(0.19f, 0.028f, 1)).fade(0.94f * see);
    p.backEdge = white(12).fade(ink);
    p.map = plain ? white(10).fade(see) : tint(0.60f, 0.10f, 0.42f * see);
    if (!glass) p.map = plain ? black(38).fade(see) : tint(0.42f, 0.09f, 0.55f * see);
    p.line = (plain ? white(92) : tint(0.93f, 0.03f, 0.95f)).fade(ink);
    p.area = white(12).fade(see);
    p.nowhere = black(62).fade(0.3f + 0.7f * see);
    p.patch = white(17).fade(ink);
    p.main = (plain ? rgb(0xF8D14F) : tint(0.86f, 0.115f, 1)).fade(ink);
    p.mainInk = rgb(0x111215).fade(ink);
    p.shack = rgb(0xEDEEF0).fade(ink);
    p.faint = white(46).fade(ink);
    p.faintInk = white(74).fade(ink);
    p.number = white(100).fade(strong);
    p.rim = rgb(0x111215, 0.75f).fade(strong);
    p.title = rgb(0xEDEEF0).fade(strong);
    p.quiet = rgb(0xB8BCC3).fade(ink);
    p.stairs = white(86).fade(ink);
    p.basement = rgb(0xFF7A7A).fade(ink);
    p.shadow = glass ? 0.55f : 0.9f;
    return p;
}

// `u`: units on one pixel.
class Drawing {
public:
    Drawing(const Clock& clock, int floor, const Paints& paint, float pixels, bool named) : clock_(clock), floor_(floor), p_(paint), u_(kTall / pixels), named_(named) {
        float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
        for (const auto& f : clock.floors)
            for (Pt p : f.edge) {
                x0 = std::min(x0, p.x);
                y0 = std::min(y0, p.y);
                x1 = std::max(x1, p.x);
                y1 = std::max(y1, p.y);
            }
        const bool floors = clock.floors.size() > 1;
        const float head = named ? kHead : kMargin;
        room_ = {x0 - kMargin, y0 - head, x1 - x0 + 2 * kMargin, y1 - y0 + head + (floors ? kFoot : kMargin)};
        // numbers and names may stand on the edge or a little outside
        auto reach = [&](float x, float half) {
            const float left = std::min(room_.x, x - half), right = std::max(room_.right(), x + half);
            room_.x = left;
            room_.w = right - left;
        };
        for (const auto& i : clock.items) {
            if (i.kind == Clock::Item::Number) {
                reach(i.x, i.size * 0.62f);
                const float above = y0 - (i.y - i.size * 0.5f);   // the name of the map moves up to make way
                if (above > 0) { room_.h += above; room_.y -= above; }
            } else if (i.kind == Clock::Item::Words && i.turn == 0 && readable(i)) {
                const float letters = lettersOf(i);
                for (const std::wstring& line : linesOf(i.text)) reach(i.x, text::width(line, Face::Label, letters) / 2 + 40);
            }
        }
    }

    bool draw(Image& out) {
        const int pad = p_.card ? 0 : 6;
        const int w = static_cast<int>(std::ceil(room_.w / u_)) + 2 * pad, h = static_cast<int>(std::ceil(room_.h / u_)) + 2 * pad;
        Image ink;
        if (!out.make(w, h) || !ink.make(w, h)) return false;
        Canvas base(out, 1 / u_), top(ink, 1 / u_);
        from_ = {room_.x - pad * u_, room_.y - pad * u_};
        const auto& edge = clock_.floors[floor_].edge;
        const Path map = shifted(polygon(edge, 60));
        if (p_.card) {
            const Box all{0, 0, w * u_, h * u_};
            base.fill(Path::rect(all, 95), p_.back);
            base.fill(Path::frame(all, 95, line(1)), p_.backEdge);
        }
        base.fill(map, p_.map);
        for (const auto& i : clock_.items)
            if (here(i) && i.kind == Clock::Item::Line && i.filled) base.fill(shifted(polygon(i.points, 0)), i.fill == 1 ? p_.area : p_.nowhere);
        // all walls at once, or they would be brighter where they cross
        Path walls = Path::line(Path::rounded(edge, 60, true), line(kEdge), true);
        for (const auto& i : clock_.items)
            if (here(i) && i.kind == Clock::Item::Line && i.stroke) walls.add(Path::line(Path::rounded(i.points, 45, i.closed), line(kEdge * std::min(1.f, i.size)), i.closed), {});
        top.fill(shifted(std::move(walls)), p_.line);
        for (const auto& i : clock_.items)
            if (here(i) && i.kind == Clock::Item::Thing) thing(base, top, i);
        for (const auto& i : clock_.items)
            if (here(i) && i.kind == Clock::Item::Words && readable(i)) words(top, i);
        for (const auto& i : clock_.items)
            if (here(i) && i.kind == Clock::Item::Number) number(top, i);
        head(top);
        shadow(out, ink, 0, 0, std::max(1.f, 15 / u_), p_.shadow);
        lay(out, ink, 0, 0);
        return true;
    }

private:
    static constexpr float kEdge = 19, kNumber = 1.02f;
    const Clock& clock_;
    int floor_;
    const Paints& p_;
    float u_;
    bool named_;
    Box room_;
    Pt from_;

    bool here(const Clock::Item& i) const { return i.floor < 0 || i.floor == floor_; }
    Pt at(Pt p) const { return p - from_; }
    Path shifted(Path p) const {
        for (Pt& q : p.pts) q = q - from_;
        return p;
    }
    // Never thinner than a pixel and a half.
    float line(float units) const { return std::max(units, (units <= 1 ? 1.f : 1.5f) * u_); }
    static Path polygon(const std::vector<Pt>& points, float radius) {
        Path p;
        p.add(Path::rounded(points, radius, true));
        return p;
    }

    // Small names are drawn a little larger than in the pack, so that they can still be read. If they had to be much larger they
    // would cover the numbers, and are left out.
    float lettersOf(const Clock::Item& i) const { return std::min(std::max(i.size * 1.16f, (i.size > 55 ? 9.6f : 7.2f) * u_), i.size * 1.5f); }
    bool readable(const Clock::Item& i) const { return lettersOf(i) >= 5.5f * u_; }
    static std::vector<std::wstring> linesOf(const std::wstring& s) {
        std::vector<std::wstring> lines{L""};
        for (wchar_t ch : s) {
            if (ch == L'\n') lines.emplace_back();
            else lines.back().push_back(ch);
        }
        return lines;
    }

    // Letters with something dark around them, as many of them lie on a wall.
    void letters(Canvas& c, const Path& path, Pt where, float around, Rgba dark, Rgba colour) {
        Path rim;
        for (int k = 0; k < 8; ++k) rim.add(path, Pt{std::cos(k * 0.7854f), std::sin(k * 0.7854f)} * around);
        c.fill(rim, dark, where);
        c.fill(path, colour, where);
    }

    void number(Canvas& c, const Clock::Item& i) {
        const auto& t = text::shape(std::to_wstring(i.n), Face::Number, i.size * kNumber);
        const Pt centre = at({i.x, i.y});
        letters(c, t.path, {centre.x - t.width / 2, c.snap(centre.y + t.cap / 2)}, line(14), p_.rim, p_.number);
    }

    void words(Canvas& c, const Clock::Item& i) {
        const std::vector<std::wstring> lines = linesOf(i.text);
        const float size = lettersOf(i), step = size * 1.02f;
        Path all;
        for (size_t k = 0; k < lines.size(); ++k) {
            const auto& t = text::shape(lines[k], Face::Label, size);
            all.add(t.path, {i.x - t.width / 2, i.y + (k - (lines.size() - 1) / 2.f) * step + t.cap / 2});
        }
        letters(c, shifted(turned(std::move(all), {i.x, i.y}, i.turn)), {}, line(8), p_.rim.fade(0.8f), p_.title);
    }

    void thing(Canvas& base, Canvas& top, const Clock::Item& i) {
        const Box b{i.x - i.w / 2, i.y - i.h / 2, i.w, i.h};
        const Pt centre{i.x, i.y};
        const float side = std::min(i.w, i.h);
        auto place = [&](Path p) { return shifted(turned(std::move(p), centre, i.turn)); };
        auto label = [&](const wchar_t* usual, float size, Rgba colour) {
            const std::wstring& s = i.text.empty() ? usual : i.text;
            if (s.empty()) return;
            const float share = i.size > 0 ? i.size : size;
            float letters = std::max(side * share * 0.9f, 9.5f * u_);
            const float wide = text::width(s, Face::Label, letters);
            if (wide > i.w * 0.86f) letters *= std::max(i.w * 0.86f / wide, 0.7f);
            text::draw(top, s, Face::Label, letters, colour, at(centre), Align::Centre);
        };
        switch (i.n) {
        case Main:
            // most are small. One that takes up half of the map is only tinted, or it would be all that is seen
            if (side > 450) {
                base.fill(place(Path::rect(b, 34)), p_.main.fade(0.24f));
                top.fill(place(Path::frame(b, 34, line(kEdge))), p_.main);
                label(L"M", 0.42f, p_.main);
            } else {
                top.fill(place(Path::rect(b, 34)), p_.main);
                label(L"M", 0.6f, p_.mainInk);
            }
            break;
        case Shack:
            top.fill(place(Path::rect(b, 34)), p_.shack);
            label(L"S", 0.66f, p_.mainInk);
            break;
        case PalletGym: {
            const float l = b.x + b.w / 12, r = b.right() - b.w / 12, t = b.y + b.h / 12, d = b.bottom() - b.h / 12;
            top.fill(place(Path::line(Path::rounded({{l, t}, {r, t}, {r, b.y + b.h * 2 / 3}}, 30, false), line(kEdge))), p_.faint);
            top.fill(place(Path::line(Path::rounded({{l, b.y + b.h / 3}, {l, d}, {r, d}}, 30, false), line(kEdge))), p_.faint);
            label(L"P", 0.66f, p_.faintInk);
            break;
        }
        case Tower:
            if (i.shape == 2) top.fill(place(Path::line(circleOf(b.in(kEdge / 2)), line(kEdge), true)), p_.faint);
            else top.fill(place(Path::frame(b, 30, line(kEdge))), p_.faint);
            label(L"WT", 0.4f, p_.faintInk);
            break;
        case Wall:
            if (i.shape == 2 && i.filled) {
                base.fill(place(Path::ellipse(b)), p_.nowhere);
            } else if (i.filled) {
                base.fill(place(Path::rect(b, 24)), p_.patch);
            } else if (i.shape == 2) {
                top.fill(place(Path::line(circleOf(b.in(kEdge / 2)), line(kEdge), true)), p_.faint);
            } else {
                top.fill(place(Path::frame(b, 24, line(kEdge))), p_.faint);
            }
            label(L"", 0.45f, p_.faintInk);
            break;
        case Stairs:
        case BasementStairs:
            for (int k = 0; k < 6; ++k) {
                const float y = b.y + b.h * (1 + 2 * k) / 12, in = b.w * k / 12;
                top.fill(place(Path::rect({b.x + in, y - b.h / 15, b.w - 2 * in, b.h / 7.5f})), i.n == Stairs ? p_.stairs : p_.basement);
            }
            break;
        case Vehicle:
            base.fill(place(Path::rect(b, 24)), p_.patch);
            label(L"T/C/B/H", 0.34f, p_.faintInk);
            break;
        }
    }

    static std::vector<Pt> circleOf(Box b) { return Path::ellipse(b).pts; }

    void head(Canvas& c) {
        const float left = room_.x + kMargin, room = room_.w - 2 * kMargin;
        if (named_) {
            const float y = room_.y + kHead / 2 + 8;
            const std::wstring name = clock_.title();
            float size = 134;
            // it may begin a little further out before it has to be smaller
            const float wide = text::width(name, Face::Strong, size), most = room + kMargin * 0.9f;
            if (wide > most) size *= most / wide;
            const float x = wide > room ? left - std::min(kMargin * 0.45f, (std::min(wide, most) - room) / 2) : left;
            text::draw(c, name, Face::Strong, size, p_.title, at({x, y}));
        }
        if (clock_.floors.size() < 2) return;
        // which floor this is
        float fx = left;
        const float fy = room_.y + room_.h - kFoot / 2 + 6, letters = std::max(100.f, 11 * u_);
        for (size_t k = 0; k < clock_.floors.size(); ++k) {
            std::wstring s = clock_.floors[k].name;
            for (size_t n = 1; n < s.size(); ++n) s[n] = static_cast<wchar_t>(towlower(s[n]));
            const bool on = static_cast<int>(k) == floor_;
            c.fill(Path::circle(at({fx + letters * 0.2f, fy}), letters * 0.2f), on ? p_.main : p_.quiet.fade(0.45f));
            fx += letters * 0.62f;
            fx += text::draw(c, s, on ? Face::Strong : Face::Text, letters, on ? p_.title : p_.quiet.fade(0.8f), at({fx, fy})) + letters * 0.8f;
        }
    }
};

// The pack's own picture. All of them are part of the program.
bool pictureOf(const Clock& c, int floor, int height, Image& out) {
    const std::wstring name = L"PICTURE_" + std::to_wstring(&c - clocks().data()) + L"_" + std::to_wstring(floor);
    const HRSRC found = FindResourceW(nullptr, name.c_str(), RT_RCDATA);
    const HGLOBAL loaded = found ? LoadResource(nullptr, found) : nullptr;
    return loaded && readPicture(LockResource(loaded), SizeofResource(nullptr, found), height, out);
}

// The name is part of these pictures, in the same place on all of them. Without it the card begins below that, with the same round
// corners as before.
void cutName(Image& card) {
    constexpr float kName = 80.f / 854;   // names end at 77 of 854, and no map begins before 87
    const int cut = static_cast<int>(std::ceil(card.h * kName));
    Image rest;
    if (cut >= card.h || !rest.make(card.w, card.h - cut)) return;
    for (int y = 0; y < rest.h; ++y) {
        const uint32_t *from = card.row(y + cut), *corner = card.row(y);
        uint32_t* to = rest.row(y);
        std::copy_n(from, card.w, to);
        for (int x = 0; x < card.w && y < cut; ++x) {
            const uint32_t a = corner[x] >> 24;
            if (a == 255) continue;
            to[x] = 0;
            for (int s = 0; s < 32; s += 8) to[x] |= ((from[x] >> s & 255) * a + 127) / 255 << s;
        }
    }
    card = std::move(rest);
}
}  // namespace

const std::vector<Clock>& clocks() {
    static const std::vector<Clock> all = readAll();
    return all;
}

bool drawClock(const Clock& clock, int floor, const Style& style, float height, Image& out) {
    if (floor < 0 || floor >= static_cast<int>(clock.floors.size())) return false;
    if (style.look == Look::Fog) {
        if (!pictureOf(clock, floor, static_cast<int>(std::lround(height)), out)) return false;
        if (!style.name) cutName(out);
        if (style.colour) recolour(out, kColours[style.colour].hue, kColours[style.colour].strength);
        return true;
    }
    const Paints p = paints(style);
    return Drawing(clock, floor, p, height, style.name).draw(out);
}
