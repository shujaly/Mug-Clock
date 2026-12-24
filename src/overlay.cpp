#include "overlay.h"
#include "screen.h"
#include "text.h"

namespace {
constexpr UINT_PTR kTurnFloor = 1, kFadeIn = 2;
constexpr UINT kFloorTime = 4000;
constexpr DWORD kStyle = WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE;
}

bool Overlay::create(HINSTANCE instance) {
    WNDCLASSEXW c{sizeof c};
    c.lpfnWndProc = proc;
    c.hInstance = instance;
    c.lpszClassName = L"MugClockOverlay";
    c.hCursor = LoadCursorW(nullptr, IDC_SIZEALL);
    RegisterClassExW(&c);
    window_ = CreateWindowExW(kStyle | WS_EX_TRANSPARENT, c.lpszClassName, L"Mug Clock Overlay", WS_POPUP, 0, 0, 0, 0, nullptr, nullptr, instance, this);
    return window_ != nullptr;
}

LRESULT CALLBACK Overlay::proc(HWND w, UINT m, WPARAM a, LPARAM b) {
    if (m == WM_NCCREATE) SetWindowLongPtrW(w, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(reinterpret_cast<CREATESTRUCTW*>(b)->lpCreateParams));
    auto* self = reinterpret_cast<Overlay*>(GetWindowLongPtrW(w, GWLP_USERDATA));
    return self && self->window_ ? self->handle(m, a, b) : DefWindowProcW(w, m, a, b);
}

LRESULT Overlay::handle(UINT m, WPARAM a, LPARAM b) {
    switch (m) {
    case WM_TIMER:
        if (a == kTurnFloor && floors_.size() > 1) {
            floor_ = (floor_ + 1) % floors_.size();
            push();
        } else if (a == kFadeIn) {
            fade_ = std::min(255, fade_ + 32);
            if (fade_ == 255) KillTimer(window_, kFadeIn);
            push();
        }
        return 0;
    case WM_MOUSEACTIVATE:
        return MA_NOACTIVATE;
    case WM_LBUTTONDOWN:
        if (!loose_) return 0;
        hold_ = {GET_X_LPARAM(b), GET_Y_LPARAM(b)};
        dragging_ = true;
        SetCapture(window_);
        return 0;
    case WM_MOUSEMOVE:
        if (dragging_) {
            POINT p{GET_X_LPARAM(b), GET_Y_LPARAM(b)};
            ClientToScreen(window_, &p);
            drag(p);
        }
        return 0;
    case WM_LBUTTONUP:
        if (dragging_) ReleaseCapture();
        return 0;
    case WM_CAPTURECHANGED:
        if (dragging_) {
            dragging_ = false;
            learned();
            update();
            if (moved) moved(place_, size_);
        }
        return 0;
    case WM_MOUSEWHEEL: {
        if (!loose_) return 0;
        const float to = std::clamp(std::round(size_ + 5.f * GET_WHEEL_DELTA_WPARAM(a) / WHEEL_DELTA), kSmallest, kLargest);
        if (to != size_ && moved) moved(place_, to);
        return 0;
    }
    }
    return DefWindowProcW(window_, m, a, b);
}

// It was moved or resized, so nobody has to be told how any more.
void Overlay::learned() {
    if (hint_) stale_ = true;
    hint_ = false;
}

int Overlay::margin() const { return static_cast<int>((area_.bottom - area_.top) * 0.014f); }
SIZE Overlay::extent() const { return floors_.empty() ? SIZE{} : SIZE{floors_[floor_].w, floors_[floor_].h}; }

POINT Overlay::position() const {
    const SIZE s = extent();
    const int m = margin();
    const float roomX = static_cast<float>(area_.right - area_.left - 2 * m - s.cx), roomY = static_cast<float>(area_.bottom - area_.top - 2 * m - s.cy);
    // between the margins, but it may be pulled over them up to the edge of the screen
    const LONG x = area_.left + m + std::lround(place_.x * roomX), y = area_.top + m + std::lround(place_.y * roomY);
    return {std::clamp(x, area_.left, std::max(area_.left, area_.right - s.cx)), std::clamp(y, area_.top, std::max(area_.top, area_.bottom - s.cy))};
}

void Overlay::drag(POINT mouse) {
    const SIZE s = extent();
    const int m = margin();
    auto along = [&](LONG at, LONG from, LONG to, LONG length) {
        const float room = static_cast<float>(to - from - 2 * m - length);
        if (room <= 1) return 0.f;
        const float v = static_cast<float>(at - from - m);
        // it catches at both ends and in the middle
        for (float stop : {0.f, room / 2, room})
            if (std::abs(v - stop) < m * 0.8f) return stop / room;
        return std::clamp(v, -static_cast<float>(m), room + m) / room;
    };
    place_ = {along(mouse.x - hold_.x, area_.left, area_.right, s.cx), along(mouse.y - hold_.y, area_.top, area_.bottom, s.cy)};
    const POINT p = position();
    SetWindowPos(window_, nullptr, p.x, p.y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
}

void Overlay::show(const Clock* clock, bool loose) {
    if (clock == clock_ && loose == loose_) return;
    if (!loose && dragging_) ReleaseCapture();
    if (loose != loose_) SetWindowLongPtrW(window_, GWL_EXSTYLE, loose ? kStyle : kStyle | WS_EX_TRANSPARENT);
    if (clock != clock_) {
        floor_ = 0;
        fade_ = 0;
    }
    clock_ = clock;
    loose_ = loose;
    stale_ = true;
    update();
}

void Overlay::set(const Style& style, float size, Place place) {
    if (size != size_ || !(place == place_)) learned();
    Style same = style;
    if (style.look == Look::Fog) same.transparency = style_.transparency;   // its picture stays the same, see push()
    if (!(same == style_) || size != size_) stale_ = true;
    style_ = style;
    size_ = size;
    place_ = place;
    update();
}

void Overlay::within(const RECT& area) {
    if (EqualRect(&area, &area_)) return;
    if (area.bottom - area.top != area_.bottom - area_.top) stale_ = true;
    area_ = area;
    update();
}

void Overlay::raise() {
    if (shown_) SetWindowPos(window_, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOSENDCHANGING);
}

// The floor that is shown.
const Image& Overlay::picture() {
    Image& all = floors_[floor_];
    if (all.px) return all;
    const float height = standardHeight(area_.bottom - area_.top) * size_ / 100;
    if (!drawClock(*clock_, static_cast<int>(floor_), style_, height, all)) all.free();
    if (!all.px || !loose_) return all;
    // shows that it can be taken hold of
    Canvas c(all);
    const Box edge{0, 0, static_cast<float>(all.w), static_cast<float>(all.h)};
    const float corner = height * 0.039f;
    c.fill(Path::rect(edge, corner), black(1));   // or a click would go through where nothing is drawn
    c.fill(Path::frame(edge, corner, 2), rgb(0xEDEEF0, 0.9f));
    const wchar_t* hint = L"Drag To Move, Scroll To Resize";
    const float wide = text::width(hint, text::Face::Strong, 13);
    const Box pill{(all.w - wide) / 2 - 11, all.h - 40.f, wide + 22, 26};
    if (!hint_ || pill.x < 6) return all;
    c.fill(Path::rect(pill, 13), rgb(0xEDEEF0));
    text::draw(c, hint, text::Face::Strong, 13, rgb(0x111215), {all.w / 2.f, pill.cy()}, text::Align::Centre);
    return all;
}

void Overlay::update() {
    if (!clock_) {
        KillTimer(window_, kTurnFloor);
        KillTimer(window_, kFadeIn);
        if (shown_) ShowWindow(window_, SW_HIDE);
        shown_ = false;
        // nothing is kept that isn't seen
        floors_.clear();
        stale_ = true;
        return;
    }
    if (stale_) {
        floors_.clear();
        floors_.resize(clock_->floors.size());
        if (floor_ >= floors_.size()) floor_ = 0;
        stale_ = false;
    }
    push();
    if (!shown_) {
        SetWindowPos(window_, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
        shown_ = true;
    }
    if (fade_ < 255) SetTimer(window_, kFadeIn, 15, nullptr);
    if (floors_.size() > 1) SetTimer(window_, kTurnFloor, kFloorTime, nullptr);
    else KillTimer(window_, kTurnFloor);
}

// Hands the picture over to Windows.
void Overlay::push() {
    if (floors_.empty() || !picture().px) return;
    const Image& image = floors_[floor_];
    POINT at = position(), from{0, 0};
    // the detector reads there, and must not find the name of an old map
    const RECT here{at.x, at.y, at.x + image.w, at.y + image.h}, opening = openingPart(area_), details = detailsPart(area_);
    RECT both;
    if (const bool secret = IntersectRect(&both, &here, &opening) || IntersectRect(&both, &here, &details); secret != secret_) {
        SetWindowDisplayAffinity(window_, secret ? WDA_EXCLUDEFROMCAPTURE : WDA_NONE);
        secret_ = secret;
    }
    SIZE size{image.w, image.h};
    // the looks drawn here are see-through by themselves; a picture has to be made so
    const float solid = style_.look == Look::Fog ? 1 - style_.transparency : 1;
    BLENDFUNCTION blend{AC_SRC_OVER, 0, static_cast<BYTE>(std::lround(fade_ * solid)), AC_SRC_ALPHA};
    GdiFlush();
    UpdateLayeredWindow(window_, nullptr, &at, &size, image.dc, &from, 0, &blend, ULW_ALPHA);
}
