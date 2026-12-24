#include "window.h"
#include "../res/resource.h"
#include "text.h"
#include <dwmapi.h>

namespace {
constexpr UINT_PTR kMove = 1;
constexpr DWORD kStyle = WS_POPUP | WS_MINIMIZEBOX;

UINT mods() {
    return (GetKeyState(VK_CONTROL) < 0 ? MOD_CONTROL : 0) | (GetKeyState(VK_SHIFT) < 0 ? MOD_SHIFT : 0) | (GetKeyState(VK_MENU) < 0 ? MOD_ALT : 0);
}
}  // namespace

bool Window::open(HINSTANCE instance) {
    if (window_) {
        if (IsIconic(window_)) ShowWindow(window_, SW_RESTORE);
        SetForegroundWindow(window_);
        return true;
    }
    static const ATOM once = [&] {
        WNDCLASSEXW c{sizeof c};
        c.lpfnWndProc = proc;
        c.hInstance = instance;
        c.lpszClassName = L"MugClockSettings";
        c.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        c.hIcon = LoadIconW(instance, MAKEINTRESOURCEW(IDI_APP));
        return RegisterClassExW(&c);
    }();
    if (!once) return false;
    // in the middle of the screen that the mouse is on
    POINT mouse{};
    GetCursorPos(&mouse);
    MONITORINFO screen{sizeof screen};
    GetMonitorInfoW(MonitorFromPoint(mouse, MONITOR_DEFAULTTOPRIMARY), &screen);
    const RECT& r = screen.rcWork;
    window_ = CreateWindowExW(WS_EX_APPWINDOW, L"MugClockSettings", L"Mug Clock", kStyle, r.left, r.top, 16, 16, nullptr, nullptr, instance, this);
    if (!window_) return false;
    const BOOL dark = TRUE;
    const DWORD corners = DWMWCP_ROUND, backdrop = DWMSBT_TRANSIENTWINDOW;
    const COLORREF border = RGB(43, 44, 49);
    DwmSetWindowAttribute(window_, DWMWA_USE_IMMERSIVE_DARK_MODE, &dark, sizeof dark);
    DwmSetWindowAttribute(window_, DWMWA_WINDOW_CORNER_PREFERENCE, &corners, sizeof corners);
    DwmSetWindowAttribute(window_, DWMWA_BORDER_COLOR, &border, sizeof border);
    DwmSetWindowAttribute(window_, DWMWA_SYSTEMBACKDROP_TYPE, &backdrop, sizeof backdrop);
    const MARGINS all{-1, -1, -1, -1};
    DwmExtendFrameIntoClientArea(window_, &all);
    scale_ = GetDpiForWindow(window_) / 96.f;
    const int w = static_cast<int>(std::lround(View::kWide * scale_)), h = static_cast<int>(std::lround(View::kTall * scale_));
    SetWindowPos(window_, nullptr, (r.left + r.right - w) / 2, (r.top + r.bottom - h) / 2, w, h, SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
    view.reset();
    ShowWindow(window_, SW_SHOW);
    SetForegroundWindow(window_);
    UpdateWindow(window_);
    if (opened) opened(true);
    return true;
}

void Window::close() { if (window_) DestroyWindow(window_); }
void Window::refresh() { if (window_) touched(); }

LRESULT CALLBACK Window::proc(HWND w, UINT m, WPARAM a, LPARAM b) {
    if (m == WM_NCCREATE) {
        auto* self = static_cast<Window*>(reinterpret_cast<CREATESTRUCTW*>(b)->lpCreateParams);
        SetWindowLongPtrW(w, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
        self->window_ = w;
    }
    auto* self = reinterpret_cast<Window*>(GetWindowLongPtrW(w, GWLP_USERDATA));
    return self ? self->handle(m, a, b) : DefWindowProcW(w, m, a, b);
}

Pt Window::at(LPARAM b) const { return {GET_X_LPARAM(b) / scale_, GET_Y_LPARAM(b) / scale_}; }

// Something is different: paint it, and keep on painting for as long as something moves.
void Window::touched() {
    InvalidateRect(window_, nullptr, FALSE);
    if (moving_) return;
    moving_ = true;
    last_ = GetTickCount64();
    SetTimer(window_, kMove, USER_TIMER_MINIMUM, nullptr);
}

LRESULT Window::handle(UINT m, WPARAM a, LPARAM b) {
    switch (m) {
    case WM_NCCALCSIZE:
        if (a) return 0;   // all of it is ours
        break;
    case WM_NCACTIVATE:   // only its looks: Windows also sends this to make a window blink
        view.active = a != 0;
        touched();
        return DefWindowProcW(window_, m, a, -1);
    case WM_ACTIVATE:
        if (LOWORD(a) == WA_INACTIVE) {
            view.settle();
            touched();
        }
        break;
    case WM_NCHITTEST: {
        POINT p{GET_X_LPARAM(b), GET_Y_LPARAM(b)};
        ScreenToClient(window_, &p);
        return view.empty({p.x / scale_, p.y / scale_}) ? HTCAPTION : HTCLIENT;
    }
    case WM_NCLBUTTONDOWN:
        view.settle();
        touched();
        break;
    case WM_NCRBUTTONUP:
        return 0;
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        const HDC dc = BeginPaint(window_, &ps);
        view.draw(picture_, scale_);
        GdiFlush();
        BitBlt(dc, 0, 0, picture_.w, picture_.h, picture_.dc, 0, 0, SRCCOPY);
        EndPaint(window_, &ps);
        return 0;
    }
    case WM_TIMER: {
        const uint64_t now = GetTickCount64();
        const bool busy = view.tick(std::min<float>(static_cast<float>(now - last_), 50.f) / 1000);
        last_ = now;
        InvalidateRect(window_, nullptr, FALSE);
        if (!busy) {
            moving_ = false;
            KillTimer(window_, kMove);
        }
        return 0;
    }
    case WM_MOUSEMOVE:
        if (!tracking_) {
            TRACKMOUSEEVENT t{sizeof t, TME_LEAVE, window_, 0};
            tracking_ = TrackMouseEvent(&t);
        }
        if (view.move(at(b))) {
            touched();
            if (a & MK_LBUTTON) UpdateWindow(window_);   // drawing the clock takes so long that it would wait until the mouse rests
        }
        return 0;
    case WM_MOUSELEAVE:
        tracking_ = false;
        view.leave();
        touched();
        return 0;
    case WM_LBUTTONDOWN:
    case WM_LBUTTONDBLCLK:
        SetCapture(window_);
        view.press(at(b));
        touched();
        return 0;
    case WM_LBUTTONUP:
        ReleaseCapture();
        view.release(at(b));
        if (window_) touched();
        return 0;
    case WM_MOUSEWHEEL: {
        POINT p{GET_X_LPARAM(b), GET_Y_LPARAM(b)};
        ScreenToClient(window_, &p);
        view.wheel({p.x / scale_, p.y / scale_}, static_cast<float>(GET_WHEEL_DELTA_WPARAM(a)) / WHEEL_DELTA);
        touched();
        return 0;
    }
    case WM_SETCURSOR:
        if (LOWORD(b) == HTCLIENT) {
            POINT p;
            GetCursorPos(&p);
            ScreenToClient(window_, &p);
            SetCursor(LoadCursorW(nullptr, view.types({p.x / scale_, p.y / scale_}) ? IDC_IBEAM : IDC_ARROW));
            return TRUE;
        }
        break;
    case WM_SYSKEYDOWN:
        if (a == VK_F4) break;
        [[fallthrough]];
    case WM_KEYDOWN: {
        if (view.listens() && (HIWORD(b) & KF_REPEAT)) return 0;   // it is still the key that got it to listen
        const bool used = view.key(static_cast<UINT>(a), mods());
        if (!window_) return 0;
        if (used) {
            // the letter of a key that did something is not to be typed as well
            MSG next;
            PeekMessageW(&next, window_, WM_CHAR, WM_CHAR, PM_REMOVE);
            PeekMessageW(&next, window_, WM_SYSCHAR, WM_SYSCHAR, PM_REMOVE);
        }
        touched();
        if (used) return 0;
        break;
    }
    case WM_CHAR:
        view.type(static_cast<wchar_t>(a));
        touched();
        return 0;
    case WM_DPICHANGED: {
        const RECT& r = *reinterpret_cast<RECT*>(b);
        scale_ = HIWORD(a) / 96.f;
        SetWindowPos(window_, nullptr, r.left, r.top, static_cast<int>(std::lround(View::kWide * scale_)), static_cast<int>(std::lround(View::kTall * scale_)), SWP_NOZORDER | SWP_NOACTIVATE);
        touched();
        return 0;
    }
    case WM_CLOSE:
        DestroyWindow(window_);
        return 0;
    case WM_NCDESTROY: {
        const HWND was = window_;
        view.settle();
        SetWindowLongPtrW(was, GWLP_USERDATA, 0);
        window_ = nullptr;
        moving_ = tracking_ = false;
        picture_.free();
        if (opened) opened(false);
        return DefWindowProcW(was, m, a, b);
    }
    }
    return DefWindowProcW(window_, m, a, b);
}
