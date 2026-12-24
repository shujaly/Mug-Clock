#include "view.h"
#include "match.h"
#include "text.h"
#include <numbers>

namespace {
using text::Align;
using text::Face;

constexpr Rgba kBright = rgb(0xEDEEF0), kSoft = rgb(0xB8BCC3), kQuiet = rgb(0x8A8E95), kInk = rgb(0x111215), kYellow = rgb(0xF8D14F), kRaised = rgb(0x1D1E22);
constexpr float kPad = 24, kControls = kPad + 148, kField = 260, kRow = 32, kPitch = 35, kFirst = 61, kLine = 28;
constexpr float kFoot = kFirst + 8 * kPitch + kRow / 2 + 33;
constexpr float kNumber = 72, kGap = 12;
constexpr wchar_t kNamed[] = L"Show Map Name", kStartup[] = L"Start With Windows";

float rowTop(int n) { return kFirst + n * kPitch; }
Box control(int n) { return {kControls, rowTop(n), kField, kRow}; }
Box cell(Box all, int count, float n) { return Box{all.x + all.w / count * n, all.y, all.w / count, all.h}.in(2); }

const wchar_t* const kLooks[] = {L"Original", L"Outline", L"Fog Companion"};
// Their names are not equally long, and so are their cells. In between it goes over from one to the next.
Box lookCell(float n) {
    const Box all = control(1);
    float wide[3], rest = all.w;
    for (int i = 0; i < 3; ++i) rest -= wide[i] = text::width(kLooks[i], Face::Strong, 13);
    auto edge = [&](int i) {
        float x = all.x + rest / 3 * i;
        for (int k = 0; k < i; ++k) x += wide[k];
        return x;
    };
    const int i = std::clamp(static_cast<int>(n), 0, 2);
    const float part = std::clamp(n - i, 0.f, 1.f);
    const float from = std::lerp(edge(i), edge(std::min(i + 1, 2)), part), to = std::lerp(edge(i + 1), edge(std::min(i + 2, 3)), part);
    return Box{from, all.y, to - from, all.h}.in(2);
}

struct Pen {
    Canvas& c;

    void fill(Box b, float radius, Rgba colour) { c.fill(Path::rect(b, radius), colour); }
    void ring(Box b, float radius, float width, Rgba colour) { c.fill(Path::frame(b, radius, width), colour); }
    void lit(Box b, float radius) { c.fade(Path::frame(b, radius, 1), white(13), b.y, b.y + 7); }
    // Something is typed or slid in it.
    void well(Box b, Rgba edge) {
        fill(b.in(1), 5, black(28));
        ring(b, 6, 1, edge);
    }
    void focus(bool on, Box b, float radius) { if (on) ring(b.in(-4), radius + 4, 2, kBright); }
    void line(std::vector<Pt> points, Pt at, float width, Rgba colour) { c.fill(Path::line(points, width), colour, at); }
    void tick(Pt at, float width, Rgba colour) { line({{-4, 0.3f}, {-1, 3.2f}, {4.2f, -3}}, at, width, colour); }
    void cross(Pt at, float reach, float width, Rgba colour) {
        line({{-reach, -reach}, {reach, reach}}, at, width, colour);
        line({{-reach, reach}, {reach, -reach}}, at, width, colour);
    }
};

Rgba veil(float light, bool down, float rest, float over, float held) { return white(down ? held : rest + (over - rest) * light); }
// "The MacMillan Estate" is as clear without its first word, and fits beside the longer names.
std::wstring place(const std::wstring& realm) { return realm.starts_with(L"The ") ? realm.substr(4) : realm; }
std::wstring figure(float v) { return std::to_wstring(std::lround(v)); }

// The two longest names would not fit, and be the same where they are cut off.
std::wstring brief(const std::wstring& title) {
    constexpr std::wstring_view kLong = L"Raccoon City Police Station ";
    return title.starts_with(kLong) ? L"RPD " + title.substr(kLong.size()) : title;
}
// What else somebody may look for.
std::wstring also(const Clock& c) { return c.realm == L"Raccoon City" ? L" RPD" : c.name == L"Treatment Theater" ? L" Theatre" : L""; }
}  // namespace

// ---- where things are

Box View::list() const {
    const float tall = std::min<float>(static_cast<float>(rows_.size()), 10) * kLine + 8;
    return {kControls, rowTop(0) + kRow + 4, kField, std::max(tall, kLine + 8)};
}

Box View::box(int id) const {
    if (id >= Look0 && id <= Look2) return lookCell(static_cast<float>(id - Look0));
    if (id >= Colour0 && id <= Colour7) return {kControls + (id - Colour0) * 32.f - 4, rowTop(2), 32, kRow};
    if (id >= Place0 && id <= Place3) return cell(control(5), 4, static_cast<float>(id - Place0));
    if (id >= Row0) {
        const Box in = list().in(4);
        return {in.x, in.y + (id - Row0) * kLine - scroll_, in.w, kLine};
    }
    switch (id) {
    case Shut: return {kWide - 46, 0, 46, 36};
    case Map: return control(0);
    case MapClear: return {kControls + kField - 32, rowTop(0), 32, kRow};
    case Size: return {kControls, rowTop(3), kField - kNumber - kGap, kRow};
    case SizeField: return {kControls + kField - kNumber, rowTop(3), kNumber, kRow};
    case Clear: return {kControls, rowTop(4), kField - kNumber - kGap, kRow};
    case ClearField: return {kControls + kField - kNumber, rowTop(4), kNumber, kRow};
    case Key: return control(6);
    case KeyClear: return {kControls + kField - 32, rowTop(6), 32, kRow};
    case Named: return {kControls, rowTop(7) + 4, 24 + text::width(kNamed, Face::Text, 13), 24};
    case Startup: return {kControls, rowTop(8) + 4, 24 + text::width(kStartup, Face::Text, 13), 24};
    case Quit: return {kPad, kFoot, 72, kRow};
    case List: return list();
    }
    return {};
}

View::Id View::at(Pt p) const {
    if (open_ && list().has(p)) {
        if (!list().in(4).has(p)) return List;
        const int row = static_cast<int>((p.y - list().y - 4 + scroll_) / kLine);
        return row < static_cast<int>(rows_.size()) ? static_cast<Id>(Row0 + row) : List;
    }
    if (panel.settings.key && box(KeyClear).has(p)) return KeyClear;
    if (panel.picked >= 0 && !open_ && box(MapClear).has(p)) return MapClear;
    for (int id = Shut; id <= Quit; ++id)
        if (id != KeyClear && id != MapClear && box(id).has(p)) return static_cast<Id>(id);
    return None;
}

bool View::types(Pt p) const {
    const Id id = at(p);
    return id == SizeField || id == ClearField || (id == Map && open_);
}

// Which corner the clock is in, or -1.
int View::corner() const {
    const Place p = panel.settings.place;
    auto end = [](float v) { return std::abs(v) < 0.004f ? 0 : std::abs(v - 1) < 0.004f ? 1 : -9; };
    const int x = end(p.x), y = end(p.y);
    return x < 0 || y < 0 ? -1 : x + 2 * y;
}

// ---- how it looks

void View::draw(Image& to, float scale) {
    const int w = static_cast<int>(std::lround(kWide * scale)), h = static_cast<int>(std::lround(kTall * scale));
    if (!to.make(w, h)) return;
    GdiFlush();
    Canvas c(to, scale);
    Pen pen{c};
    const Settings& s = panel.settings;
    auto light = [&](int id) { return light_[id]; };
    auto down = [&](int id) { return held_ == id && over_ == id; };
    auto focused = [&](int id) { return ring_ && focus_ == id && !open_; };
    auto label = [&](int row, const wchar_t* name) { text::draw(c, name, Face::Text, 13, kSoft, {kPad, rowTop(row) + kRow / 2}); };

    // the ground lets a little of what Windows puts behind it shine through
    c.fill(Path::rect({0, 0, kWide, kTall}), rgb(0x17181B, 218 / 255.f));

    // the name, with a clock whose hand points to where the clock is on the screen
    const Pt mark{kPad + 9, 32.5f};
    c.fill(Path::frame({mark.x - 9, mark.y - 9, 18, 18}, 9, 1.75f), active ? kBright : kSoft);
    c.fill(Path::line({{0, 0}, {std::cos(turn_) * 6, std::sin(turn_) * 6}}, 2, false, true), kYellow.fade(active ? 1.f : 0.75f), mark);
    text::draw(c, L"Mug Clock", Face::Strong, 18, active ? kBright : kSoft, {kPad + 27, 32.7f});

    const Box shut = box(Shut);
    if (down(Shut) || light(Shut) > 0) pen.fill(shut, 0, down(Shut) ? rgb(0xA32417) : rgb(0xC42B1C, light(Shut)));
    pen.cross({shut.cx(), shut.cy()}, 5, 1.1f, active || light(Shut) > 0 ? kBright : kSoft);
    pen.focus(focused(Shut), shut.in(5), 4);

    // the map
    label(0, L"Map");
    const Box map = box(Map);
    if (open_) {
        pen.well(map, kBright);
        const float wide = text::draw(c, typed_, Face::Text, 13, kBright, {map.x + 10, map.cy()});
        if (typed_.empty()) text::draw(c, L"Search", Face::Text, 13, kQuiet, {map.x + 12, map.cy()});
        c.fill(Path::rect({c.snap(map.x + 10 + wide), map.cy() - 8, 1, 16}), kBright);
    } else {
        pen.fill(map, 6, veil(light(Map), down(Map), 11, 18, 24));
        pen.lit(map, 6);
        const Clock* by = panel.picked >= 0 && panel.picked < static_cast<int>(clocks().size()) ? &clocks()[panel.picked] : nullptr;
        const std::wstring name = by ? brief(by->title()) : L"Automatic";
        const bool blind = !by && panel.found.empty() && panel.blind;
        const std::wstring more = by ? place(by->realm) : blind ? L"Add English To Windows" : panel.found.empty() ? L"Waiting For A Match" : brief(panel.found);
        const float room = map.w - 40, wide = text::drawWithin(c, name, Face::Text, 13, kBright, {map.x + 10, map.cy()}, room);
        if (room - wide > 40) text::drawWithin(c, more, Face::Text, 13, blind ? kYellow : kSoft, {map.x + 10 + wide + 8, map.cy()}, room - wide - 8);
        // back to automatic, or the list
        if (by) pen.cross({map.right() - 16, map.cy()}, 4, 1.3f, mix(kSoft, kBright, light(MapClear)));
        else pen.line({{-4, -2}, {0, 2}, {4, -2}}, {map.right() - 16, map.cy()}, 1.5f, mix(kSoft, kBright, 0.57f));
        pen.focus(focused(Map), map, 6);
    }

    // the look
    label(1, L"Look");
    pen.well(control(1), white(7));
    const Box plate = lookCell(look_ < 0 ? static_cast<float>(s.style.look) : look_);
    pen.fill(plate, 4, white(21));
    pen.lit(plate, 4);
    for (int i = 0; i < 3; ++i) {
        const Box b = box(Look0 + i);
        const bool on = static_cast<int>(s.style.look) == i;
        if (!on) pen.fill(b, 4, veil(light(Look0 + i), down(Look0 + i), 0, 6, 10));
        text::draw(c, kLooks[i], on ? Face::Strong : Face::Text, 13, on ? kBright : kSoft, {b.cx(), b.cy()}, Align::Centre);
        pen.focus(focused(Look0) && on, b, 4);
    }

    // the colour
    label(2, L"Colour");
    for (int i = 0; i < 8; ++i) {
        const Box b = box(Colour0 + i);
        const Pt mid{b.cx(), b.cy()};
        const bool on = s.style.colour == i;
        const float r = 8 + light(Colour0 + i) * (down(Colour0 + i) ? 0.f : 1.f);
        if (i == 0 && s.style.look != Look::Fog) {
            // the look's own colours are more than one
            c.fill(Path::circle(mid, r), rgb(0x3A3C42));
            c.fill(Path::circle(mid, r * 0.45f), kYellow);
        } else {
            c.fill(Path::circle(mid, r), rgb(kColours[i].shown));
        }
        c.fill(Path::frame({mid.x - r, mid.y - r, 2 * r, 2 * r}, r, 1), white(14));
        if (on) c.fill(Path::frame({mid.x - 12, mid.y - 12, 24, 24}, 12, 1.75f), kBright);
        if (focused(Colour0) && on) c.fill(Path::frame({mid.x - 15, mid.y - 15, 30, 30}, 15, 1.5f), kBright.fade(0.6f));
    }

    // size and transparency
    auto slider = [&](int row, const wchar_t* name, Id id, Id field, float value, float from, float to_) {
        label(row, name);
        const Box b = box(id);
        const float y = b.cy(), knob = b.x + 6 + (b.w - 12) * std::clamp((value - from) / (to_ - from), 0.f, 1.f);
        pen.fill({b.x, y - 1.5f, std::max(0.f, knob - 5.5f - b.x), 3}, 1.5f, kBright);
        pen.fill({knob + 5.5f, y - 1.5f, std::max(0.f, b.right() - knob - 5.5f), 3}, 1.5f, white(42));
        c.fill(Path::circle({knob, y}, 6 + (held_ == id ? 1 : light(id))), kBright);
        pen.focus(focused(id), {knob - 7, y - 7, 14, 14}, 7);
        const Box f = box(field);
        const bool typing = typing_ == field;
        pen.well(f, typing ? kBright : white(7 + 11 * light(field)));
        const std::wstring v = typing && !fresh_ ? typed_ : figure(value);
        const float wide = text::width(v, Face::Figures, 13);
        if (typing && fresh_) pen.fill({f.x + 8, f.cy() - 9, wide + 4, 18}, 2, white(24));
        text::draw(c, v, Face::Figures, 13, kBright, {f.x + 10, f.cy()});
        if (typing && !fresh_) c.fill(Path::rect({c.snap(f.x + 10 + wide + 0.5f), f.cy() - 8, 1, 16}), kBright);
        text::draw(c, L"%", Face::Text, 13, kSoft, {f.right() - 10, f.cy()}, Align::Right);
        pen.focus(focused(field) && !typing, f, 6);
    };
    slider(3, L"Size", Size, SizeField, s.size, kSmallest, kLargest);
    slider(4, L"Transparency", Clear, ClearField, s.style.transparency * 100, 0, 90);

    // the position
    label(5, L"Position");
    pen.well(control(5), white(7));
    const int in = corner();
    if (in >= 0) {
        const Box p = cell(control(5), 4, place_ < 0 ? static_cast<float>(in) : place_);
        pen.fill(p, 4, white(21));
        pen.lit(p, 4);
    }
    for (int i = 0; i < 4; ++i) {
        const Box b = box(Place0 + i);
        if (i != in) pen.fill(b, 4, veil(light(Place0 + i), down(Place0 + i), 0, 6, 10));
        const Rgba ink = i == in ? kBright : mix(kSoft, kBright, light(Place0 + i));
        const Box screen{c.snap(b.cx() - 9), c.snap(b.cy() - 7), 18, 14};
        pen.ring(screen, 3, 1.5f, ink);
        pen.fill({i % 2 ? screen.right() - 9 : screen.x + 3, i > 1 ? screen.bottom() - 7 : screen.y + 3, 6, 4}, 1, ink);
        pen.focus(focused(Place0) && (i == in || (in < 0 && i == 0)), b, 4);
    }

    // the key
    label(6, L"Show Or Hide");
    const Box key = box(Key);
    pen.well(key, listening_ ? kBright : white(7 + 11 * light(Key)));
    const std::wstring says = !listening_ ? keyName(s.key, s.mods) : refused_ ? L"That Key Needs Ctrl Or Alt" : L"Press A Key";
    const float said = text::draw(c, says, Face::Text, 13, listening_ ? refused_ ? kYellow : kQuiet : s.key ? kBright : kSoft, {key.x + 10, key.cy()});
    if (panel.taken && !listening_) text::drawWithin(c, L"Already In Use", Face::Text, 13, kYellow, {key.x + 10 + said + 8, key.cy()}, key.w - said - 58);
    if (s.key && !listening_) pen.cross({key.right() - 16, key.cy()}, 4, 1.3f, mix(kSoft, kBright, light(KeyClear)));
    pen.focus(focused(Key) && !listening_, key, 6);

    // what is either on or off
    auto choice = [&](Id id, const wchar_t* name, bool on) {
        const Box b = box(id);
        const Box tick{b.x, c.snap(b.cy() - 8), 16, 16};
        if (on) {
            pen.fill(tick, 4, kBright);
            pen.tick({tick.cx() + 0.1f, tick.cy() + 0.1f}, 1.8f, kInk);
        } else {
            pen.fill(tick.in(1.2f), 2.8f, veil(light(id), down(id), 0, 8, 14));
            pen.ring(tick, 4, 1.2f, white(45));
        }
        text::draw(c, name, Face::Text, 13, kBright, {b.x + 24, b.cy()});
        pen.focus(focused(id), tick, 4);
    };
    choice(Named, kNamed, s.style.name);
    choice(Startup, kStartup, panel.startup);

    // the foot
    const Box quitBox = box(Quit);
    pen.fill(quitBox, 6, veil(light(Quit), down(Quit), 11, 18, 24));
    pen.lit(quitBox, 6);
    text::draw(c, L"Quit", Face::Text, 13, kBright, {quitBox.cx(), quitBox.cy()}, Align::Centre);
    pen.focus(focused(Quit), quitBox, 6);
    text::draw(c, L"Clocks By Merlin, Fog Companion", Face::Text, 12, kQuiet, {kWide - kPad, quitBox.cy()}, Align::Right);

    if (!open_) return;
    // the list lies on top of everything
    const Box pane = list();
    constexpr float kAround = 40;
    if (paneTall_ != pane.h || paneScale_ != scale) {
        paneTall_ = pane.h;
        paneScale_ = scale;
        const int pw = static_cast<int>(std::ceil((pane.w + 2 * kAround) * scale)), ph = static_cast<int>(std::ceil((pane.h + 2 * kAround) * scale));
        Image shape(pw, ph);
        pane_.make(pw, ph);
        const Box here{kAround, kAround, pane.w, pane.h};
        Canvas(shape, scale).fill(Path::rect(here.in(1), 10), black(100));
        shadow(pane_, shape, 0, static_cast<int>(std::lround(8 * scale)), 7 * scale, 0.45f);
        Canvas top(pane_, scale);
        Pen{top}.fill(here, 11, kRaised);
        Pen{top}.ring(here, 11, 1, white(10));
    }
    lay(to, pane_, static_cast<int>(std::lround((pane.x - kAround) * scale)), static_cast<int>(std::lround((pane.y - kAround) * scale)));
    const Box inside = pane.in(4);
    const Box before = c.clip;
    c.clip = inside;
    if (rows_.empty()) text::draw(c, L"No Such Map", Face::Text, 13, kQuiet, {inside.x + 10, inside.cy()});
    for (int i = 0; i < static_cast<int>(rows_.size()); ++i) {
        const Box b = box(Row0 + i);
        if (b.bottom() < inside.y || b.y > inside.bottom()) continue;
        const int which = rows_[i];
        const bool on = which == panel.picked;
        const float glow = i == mark_ ? 10.f : on ? 7.f : 0.f;
        pen.fill(b, 6, white(held_ == Row0 + i ? 14.f : glow));
        const Clock* by = which >= 0 ? &clocks()[which] : nullptr;
        const float room = b.w - (on ? 40 : 20);
        const float wide = text::draw(c, by ? brief(by->title()) : L"Automatic", Face::Text, 13, kBright, {b.x + 10, b.cy()});
        const std::wstring more = by ? place(by->realm) : L"Reads The Map\u2019s Name";
        if (room - wide > 60) text::drawWithin(c, more, Face::Text, 12, kQuiet, {b.x + 10 + wide + 8, b.cy()}, room - wide - 8);
        if (on) pen.tick({b.right() - 16, b.cy()}, 1.6f, kBright);
    }
    c.clip = before;
    const float all = rows_.size() * kLine;
    if (all > inside.h + 1) {
        const float tall = std::max(24.f, inside.h * inside.h / all), y = inside.y + (inside.h - tall) * scroll_ / (all - inside.h);
        pen.fill({pane.right() - 4, y, 2, tall}, 1, white(32));
    }
}

bool View::tick(float seconds) {
    bool busy = false;
    for (int i = 0; i < Count; ++i) {
        const float want = over_ == i || held_ == i ? 1.f : 0.f;
        if (light_[i] == want) continue;
        const float by = seconds / 0.08f;
        light_[i] = want > light_[i] ? std::min(want, light_[i] + by) : std::max(want, light_[i] - by);
        busy = busy || light_[i] != want;
    }
    auto ease = [&](float& v, float to, float time, float close) {
        if (v == to) return;
        v = to + (v - to) * std::exp(-seconds / time);
        if (std::abs(v - to) < close) v = to;
        busy = busy || v != to;
    };
    const float look = static_cast<float>(panel.settings.style.look), place = static_cast<float>(corner());
    const Place p = panel.settings.place;
    float turn = std::atan2(p.y - 0.5f, p.x - 0.5f);
    if (!settled_) {
        look_ = look;
        place_ = place;
        turn_ = turn;
        settled_ = true;
    }
    ease(look_, look, 0.045f, 0.004f);
    if (place < 0 || place_ < 0) place_ = place;
    ease(place_, place, 0.045f, 0.004f);
    turn = turn_ + std::remainder(turn - turn_, 2 * std::numbers::pi_v<float>);   // the short way round
    ease(turn_, turn, 0.06f, 0.01f);
    ease(scroll_, scrollTo_, 0.05f, 0.4f);
    return busy;
}

// ---- what the mouse does

bool View::move(Pt p) {
    const Id was = over_;
    const int marked = mark_;
    over_ = at(p);
    const bool slides = held_ == Size || held_ == Clear;
    if (slides) slide(p.x);
    if (over_ >= Row0) mark_ = over_ - Row0;
    return slides || over_ != was || mark_ != marked;
}

void View::leave() { if (held_ == None) over_ = None; }

void View::press(Pt p) {
    over_ = at(p);
    ring_ = false;
    if (listening_ && over_ != Key) listen(false);
    if (typing_ != None) settle();
    if (open_ && over_ < List && over_ != Map) {   // a click beside the list only closes it
        opened(false);
        held_ = None;
        return;
    }
    held_ = over_;
    if (over_ != None && over_ < List) focus_ = over_ == MapClear ? Map : over_ == KeyClear ? Key : over_;
    if (over_ == Size || over_ == Clear) slide(p.x);
    if (over_ == SizeField || over_ == ClearField) enter(over_);
}

void View::release(Pt p) {
    const Id was = held_;
    held_ = None;
    over_ = at(p);
    if (was == over_ && was != None && was != Size && was != Clear) choose(was);
}

void View::wheel(Pt p, float notches) {
    if (typing_ != None) settle();
    const Id id = at(p);
    if (open_) {
        const float most = std::max(0.f, rows_.size() * kLine - list().in(4).h);
        scrollTo_ = std::clamp(scrollTo_ - notches * 3 * kLine, 0.f, most);
    } else if (id == Size || id == SizeField) {
        set(Size, panel.settings.size + 5 * notches);
    } else if (id == Clear || id == ClearField) {
        set(Clear, panel.settings.style.transparency * 100 + 5 * notches);
    }
}

float View::shown(Id field) const { return field == SizeField || field == Size ? panel.settings.size : panel.settings.style.transparency * 100; }

void View::set(Id slider, float value) {
    Settings& s = panel.settings;
    const Settings before = s;
    value = std::round(value);
    if (slider == Size || slider == SizeField) s.size = std::clamp(value, kSmallest, kLargest);
    else s.style.transparency = std::clamp(value, 0.f, 90.f) / 100;
    if (!(s == before) && changed) changed();
}

void View::slide(float x) {
    const Box b = box(held_);
    const float part = std::clamp((x - b.x - 6) / (b.w - 12), 0.f, 1.f);
    if (held_ == Clear) return set(Clear, part * 90);
    const float v = kSmallest + part * (kLargest - kSmallest);
    set(Size, std::abs(v - 100) < 3 ? 100 : v);   // it is easy to find the usual size again
}

void View::choose(int id) {
    Settings& s = panel.settings;
    const Settings before = s;
    if (id >= Row0) return take(id - Row0);
    if (id >= Look0 && id <= Look2) s.style.look = static_cast<Look>(id - Look0);
    if (id >= Colour0 && id <= Colour7) s.style.colour = id - Colour0;
    if (id >= Place0 && id <= Place3) s.place = {static_cast<float>((id - Place0) % 2), static_cast<float>((id - Place0) / 2)};
    if (id == KeyClear) s.key = s.mods = 0;
    if (id == Named) s.style.name = !s.style.name;
    if (!(s == before) && changed) changed();
    switch (id) {
    case Map: return opened(true);
    case MapClear:
        panel.picked = -1;
        if (pick) pick(-1);
        return;
    case Key: return listen(!listening_);
    case Startup:
        panel.startup = !panel.startup;
        if (startup) startup(panel.startup);
        return;
    case Shut:
        if (close) close();
        return;
    case Quit:
        if (quit) quit();
        return;
    }
}

// ---- the list of maps

void View::opened(bool on) {
    if (open_ == on) return;
    open_ = on;
    typed_.clear();
    typing_ = None;
    if (!on) return;
    filter();
    for (size_t i = 0; i < rows_.size(); ++i)
        if (rows_[i] == panel.picked) mark_ = static_cast<int>(i);
    reveal();
    scroll_ = scrollTo_;
}

void View::filter() {
    rows_.clear();
    const std::wstring want = fold(typed_);
    if (std::wstring_view(L"automatic").starts_with(want)) rows_.push_back(-1);
    const auto& all = clocks();
    for (int i = 0; i < static_cast<int>(all.size()); ++i) {
        const std::wstring here = L" " + fold(all[i].title() + L" " + all[i].realm + also(all[i]));
        bool fits = true;
        for (size_t at = 0; at < want.size() && fits;) {   // every word begins one of its words
            const size_t end = std::min(want.find(L' ', at), want.size());
            fits = here.find(L" " + want.substr(at, end - at)) != here.npos;
            at = end + 1;
        }
        if (fits) rows_.push_back(i);
    }
    mark_ = 0;
    scroll_ = scrollTo_ = 0;
}

void View::take(int row) {
    if (row < 0 || row >= static_cast<int>(rows_.size())) return;
    panel.picked = rows_[row];
    opened(false);
    if (pick) pick(panel.picked);
}

// Scrolls so that the marked row can be seen.
void View::reveal() {
    const float tall = list().in(4).h, most = std::max(0.f, rows_.size() * kLine - tall), y = mark_ * kLine;
    if (y < scrollTo_) scrollTo_ = y;
    if (y + kLine > scrollTo_ + tall) scrollTo_ = y + kLine - tall;
    scrollTo_ = std::clamp(scrollTo_, 0.f, most);
}

// ---- what the keyboard does

void View::listen(bool on) {
    if (listening_ == on) return;
    listening_ = on;
    refused_ = false;
    if (listening) listening(on);
}

void View::settle() {
    if (typing_ != None) {
        const Id field = typing_;
        typing_ = None;
        if (!typed_.empty()) set(field, static_cast<float>(_wtoi(typed_.c_str())));
        typed_.clear();
    }
    opened(false);
    listen(false);
    held_ = None;
}

void View::reset() {
    settle();
    over_ = focus_ = None;
    ring_ = settled_ = false;
    std::fill(std::begin(light_), std::end(light_), 0.f);
    tick(0);
}

// To the next thing that can be used, or back.
void View::step(int by) {
    static constexpr Id kStops[] = {Map, Look0, Colour0, Size, SizeField, Clear, ClearField, Place0, Key, Named, Startup, Quit, Shut};
    constexpr int kAll = static_cast<int>(std::size(kStops));
    int now = -1;
    for (int i = 0; i < kAll; ++i)
        if (kStops[i] <= focus_ && (i + 1 == kAll || kStops[i + 1] > focus_ || kStops[i + 1] < kStops[i])) { now = i; break; }
    if (focus_ == Shut) now = kAll - 1;
    if (focus_ == None) now = by > 0 ? -1 : 0;
    focus_ = kStops[(now + by + kAll) % kAll];
    ring_ = true;
}

// The next digits go in there.
void View::enter(Id field) {
    typing_ = field;
    typed_.clear();
    fresh_ = true;
}

bool View::key(UINT k, UINT mods) {
    Settings& s = panel.settings;
    if (listening_) {
        if (k == VK_SHIFT || k == VK_CONTROL || k == VK_MENU || k == VK_LWIN || k == VK_RWIN) return true;
        // a key that writes something would be missing wherever somebody writes
        const bool writes = MapVirtualKeyW(k, MAPVK_VK_TO_CHAR) && !(k >= VK_NUMPAD0 && k <= VK_DIVIDE);
        if (k != VK_ESCAPE && writes && !(mods & (MOD_CONTROL | MOD_ALT))) {
            refused_ = true;
            return true;
        }
        if (k != VK_ESCAPE) {
            s.key = k;
            s.mods = mods;
            if (changed) changed();
        }
        listen(false);
        return true;
    }
    if (open_) {
        const int last = static_cast<int>(rows_.size()) - 1;
        auto to = [&](int row) { mark_ = std::clamp(row, 0, std::max(0, last)); reveal(); };
        switch (k) {
        case VK_DOWN: to(mark_ + 1); return true;
        case VK_UP: to(mark_ - 1); return true;
        case VK_NEXT: to(mark_ + 9); return true;
        case VK_PRIOR: to(mark_ - 9); return true;
        case VK_RETURN: take(mark_); return true;
        case VK_ESCAPE: case VK_TAB: opened(false); return true;
        case VK_BACK:
            if (mods & MOD_CONTROL) typed_.clear();
            else if (!typed_.empty()) typed_.pop_back();
            filter();
            return true;
        }
        return false;
    }
    if (typing_ != None) {
        switch (k) {
        case VK_RETURN: settle(); return true;
        case VK_ESCAPE: typed_.clear(); settle(); return true;
        case VK_TAB: settle(); break;
        case VK_BACK:
            if (!typed_.empty()) typed_.pop_back();
            fresh_ = false;
            return true;
        case VK_UP: case VK_DOWN:
            set(typing_, (typed_.empty() ? shown(typing_) : static_cast<float>(_wtoi(typed_.c_str()))) + (k == VK_UP ? 1 : -1));
            enter(typing_);
            return true;
        default: return false;
        }
    }
    const int side = k == VK_RIGHT || k == VK_UP ? 1 : k == VK_LEFT || k == VK_DOWN ? -1 : 0;
    switch (k) {
    case VK_TAB: step(mods & MOD_SHIFT ? -1 : 1); return true;
    case VK_ESCAPE: if (close) close(); return true;
    case VK_LEFT: case VK_RIGHT: case VK_UP: case VK_DOWN: {
        const Settings before = s;
        if (focus_ >= Size && focus_ <= ClearField) { ring_ = true; set(focus_, shown(focus_) + side * (mods & MOD_SHIFT ? 10 : 1)); return true; }
        if (focus_ >= Look0 && focus_ <= Look2) s.style.look = static_cast<Look>(std::clamp(static_cast<int>(s.style.look) + side, 0, 2)), focus_ = Look0;
        else if (focus_ >= Colour0 && focus_ <= Colour7) s.style.colour = std::clamp(s.style.colour + side, 0, 7), focus_ = Colour0;
        else if (focus_ >= Place0 && focus_ <= Place3) {
            const int to = corner() < 0 ? 0 : std::clamp(corner() + side, 0, 3);
            s.place = {static_cast<float>(to % 2), static_cast<float>(to / 2)};
            focus_ = Place0;
        } else if (focus_ == Map && (k == VK_DOWN || k == VK_UP)) {
            opened(true);
            return true;
        } else return false;
        ring_ = true;
        if (!(s == before) && changed) changed();
        return true;
    }
    case VK_DELETE:
    case VK_BACK:
        if (focus_ == Key && s.key) { choose(KeyClear); return true; }
        if (focus_ == Map && panel.picked >= 0) { choose(MapClear); return true; }
        return false;
    case VK_RETURN:
    case VK_SPACE:
        if (focus_ == SizeField || focus_ == ClearField) { enter(focus_); return true; }
        if (focus_ == Map || focus_ == Key || focus_ == Named || focus_ == Startup || focus_ == Quit || focus_ == Shut) { choose(focus_); return true; }
        return false;
    }
    return false;
}

void View::type(wchar_t ch) {
    if (listening_ || ch < L' ' || ch == 127) return;
    const bool digit = ch >= L'0' && ch <= L'9';
    if (digit && !open_ && typing_ == None && (focus_ == SizeField || focus_ == ClearField)) enter(focus_);   // another number
    if (typing_ != None) {
        if (!digit) return;
        fresh_ = false;
        if (typed_.size() < 3) typed_.push_back(ch);
        return;
    }
    if (!open_) {   // anywhere else, typing looks for a map
        if (!iswalnum(ch)) return;
        opened(true);
    }
    if (typed_.size() < 40) typed_.push_back(ch);
    filter();
}
