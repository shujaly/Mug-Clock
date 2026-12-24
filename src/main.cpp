// Mug Clock: shows the clock of the map that Dead by Daylight has loaded, on top of the game.
#include "detect.h"
#include "overlay.h"
#include "text.h"
#include "window.h"
#include "../res/resource.h"
#include <objbase.h>
#include <shellapi.h>

namespace {
constexpr UINT kTray = WM_APP + 1, kOpen = WM_APP + 2, kSeen = WM_APP + 3;
constexpr UINT_PTR kSave = 1, kLook = 2;
constexpr int kKey = 1;             // and those after it
constexpr wchar_t kHub[] = L"MugClockHub";
enum Choice : UINT { OpenIt = 1, HideIt, QuitIt };

class App {
public:
    int run(HINSTANCE instance, bool quiet);

private:
    HINSTANCE instance_ = nullptr;
    HWND hub_ = nullptr;
    UINT bar_ = 0;                 // Windows has a new task bar
    Settings settings_;
    Overlay overlay_;
    Window window_;
    Detector detector_;
    Sight sight_;                  // where the game was last seen
    Detector::State seen_;         // and what was read there
    int picked_ = -1;              // by hand. It stays until another map is read, or its match is over
    bool early_ = false;           // that was before a match
    bool hidden_ = false;          // somebody pressed the key
    bool open_ = false;            // the settings are in front
    bool listening_ = false;
    UINT key_ = 0, mods_ = 0;      // the key that Windows tells about
    NOTIFYICONDATAW tray_{};
    HWINEVENTHOOK front_ = nullptr;

    static LRESULT CALLBACK proc(HWND, UINT, WPARAM, LPARAM);
    static void CALLBACK fronted(HWINEVENTHOOK, DWORD, HWND, LONG, LONG, DWORD, DWORD);
    LRESULT handle(UINT, WPARAM, LPARAM);
    void open();
    void menu();
    void toggle();
    void icon(DWORD what);
    void bindKey();
    void update();
    void look();
    void say();
    void keep();
};
App app;

// Dark menus, where this Windows has them. There is no documented way to ask for them.
void darkMenus() {
    if (const HMODULE theme = LoadLibraryExW(L"uxtheme.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32)) {
        if (const auto prefer = reinterpret_cast<int(WINAPI*)(int)>(GetProcAddress(theme, MAKEINTRESOURCEA(135)))) prefer(1);
    }
}

int App::run(HINSTANCE instance, bool quiet) {
    instance_ = instance;
    settings_ = Settings::load();
    WNDCLASSEXW c{sizeof c};
    c.lpfnWndProc = proc;
    c.hInstance = instance;
    c.lpszClassName = kHub;
    RegisterClassExW(&c);
    bar_ = RegisterWindowMessageW(L"TaskbarCreated");
    hub_ = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, kHub, L"Mug Clock", WS_POPUP, 0, 0, 0, 0, nullptr, nullptr, instance, nullptr);
    if (!hub_ || !overlay_.create(instance)) return 1;
    darkMenus();
    icon(NIM_ADD);

    overlay_.set(settings_.style, settings_.size, settings_.place);
    overlay_.moved = [this](Place place, float size) {
        settings_.place = place;
        settings_.size = size;
        window_.view.panel.settings = settings_;
        window_.refresh();
        overlay_.set(settings_.style, settings_.size, settings_.place);
        keep();
    };
    View& view = window_.view;
    view.panel.settings = settings_;
    view.changed = [this] {
        settings_ = window_.view.panel.settings;
        overlay_.set(settings_.style, settings_.size, settings_.place);
        bindKey();
        keep();
    };
    view.pick = [this](int which) {
        picked_ = which;
        early_ = seen_.menu && !seen_.map.known;
        hidden_ = false;
        update();
    };
    view.startup = [this](bool on) {
        startWithWindows(on);
        window_.view.panel.startup = startsWithWindows();
    };
    view.listening = [this](bool on) {
        listening_ = on;
        bindKey();
    };
    view.close = [this] { window_.close(); };
    view.quit = [this] { PostMessageW(hub_, WM_CLOSE, 0, 0); };
    window_.opened = [this](bool on) {
        if (!on) {
            keep();
            text::release();
            Canvas::rest();
        }
        look();
    };

    front_ = SetWinEventHook(EVENT_SYSTEM_FOREGROUND, EVENT_SYSTEM_FOREGROUND, nullptr, fronted, 0, 0, WINEVENT_OUTOFCONTEXT);
    detector_.start(hub_, kSeen);
    look();
    if (!quiet) open();

    MSG m;
    while (GetMessageW(&m, nullptr, 0, 0) > 0) {
        TranslateMessage(&m);
        DispatchMessageW(&m);
    }
    return 0;
}

void App::open() {
    window_.view.panel.startup = startsWithWindows();
    say();
    window_.open(instance_);
}

LRESULT CALLBACK App::proc(HWND w, UINT m, WPARAM a, LPARAM b) { return app.hub_ ? app.handle(m, a, b) : DefWindowProcW(w, m, a, b); }

void CALLBACK App::fronted(HWINEVENTHOOK, DWORD, HWND, LONG, LONG, DWORD, DWORD) {
    app.look();
    app.overlay_.raise();
}

LRESULT App::handle(UINT m, WPARAM a, LPARAM b) {
    switch (m) {
    case kTray:
        if (LOWORD(b) == WM_LBUTTONUP) open();
        else if (LOWORD(b) == WM_RBUTTONUP) menu();
        return 0;
    case kOpen:
        open();
        return 0;
    case kSeen: {
        // a map was read, somebody opened a menu, or the match is over
        const Match before = seen_.map;
        seen_ = detector_.state();
        if (seen_.map.known && seen_.map != before) {
            picked_ = -1;
            hidden_ = false;
        } else if (before.known && !seen_.map.known && !early_) {
            picked_ = -1;
        }
        say();
        look();
        return 0;
    }
    case WM_HOTKEY:
        toggle();
        return 0;
    case WM_TIMER:
        KillTimer(hub_, a);
        if (a == kSave) settings_.save();
        if (a == kLook) look();
        return 0;
    case WM_DISPLAYCHANGE:
        SetTimer(hub_, kLook, 500, nullptr);
        return 0;
    case WM_QUERYENDSESSION:
        return TRUE;
    case WM_ENDSESSION:
        if (a) settings_.save();
        return 0;
    case WM_CLOSE:
        detector_.stop();
        if (front_) UnhookWinEvent(front_);
        window_.close();
        settings_.save();
        icon(NIM_DELETE);
        DestroyWindow(hub_);
        return 0;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    if (bar_ && m == bar_) {
        icon(NIM_ADD);
        return 0;
    }
    return DefWindowProcW(hub_, m, a, b);
}

// Saved a moment later, so that dragging does not write all the time.
void App::keep() { SetTimer(hub_, kSave, 700, nullptr); }

void App::icon(DWORD what) {
    tray_.cbSize = sizeof tray_;
    tray_.hWnd = hub_;
    tray_.uID = 1;
    tray_.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
    tray_.uCallbackMessage = kTray;
    if (!tray_.hIcon) tray_.hIcon = static_cast<HICON>(LoadImageW(instance_, MAKEINTRESOURCEW(IDI_APP), IMAGE_ICON, GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), 0));
    wcscpy_s(tray_.szTip, L"Mug Clock");
    Shell_NotifyIconW(what, &tray_);
}

void App::menu() {
    const HMENU all = CreatePopupMenu();
    AppendMenuW(all, MF_STRING, OpenIt, L"Open Settings");
    AppendMenuW(all, hidden_ || overlay_.seen() ? MF_STRING : MF_STRING | MF_GRAYED, HideIt, hidden_ ? L"Show The Clock" : L"Hide The Clock");
    AppendMenuW(all, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(all, MF_STRING, QuitIt, L"Quit");
    SetMenuDefaultItem(all, OpenIt, FALSE);
    POINT p;
    GetCursorPos(&p);
    SetForegroundWindow(hub_);   // or the menu would stay when somebody clicks elsewhere
    const UINT choice = TrackPopupMenu(all, TPM_RETURNCMD | TPM_NONOTIFY | TPM_RIGHTBUTTON, p.x, p.y, 0, hub_, nullptr);
    PostMessageW(hub_, WM_NULL, 0, 0);
    DestroyMenu(all);
    if (choice == OpenIt) open();
    if (choice == QuitIt) PostMessageW(hub_, WM_CLOSE, 0, 0);
    if (choice == HideIt) toggle();
}

// By what can be seen: a clock that is only away because of a menu is not hidden by this.
void App::toggle() {
    hidden_ = overlay_.seen();
    update();
}

// The key is only taken from all other programs while it is of use here: in the game, and in the settings.
void App::bindKey() {
    const UINT key = !listening_ && (sight_.front || open_) ? settings_.key : 0;
    if (key == key_ && settings_.mods == mods_) return;
    key_ = 0;
    mods_ = settings_.mods;
    bool taken = false;
    // Windows wants exactly these modifiers, but somebody who plays may be holding Shift to run or Ctrl to crouch
    for (const UINT held : {0, MOD_SHIFT, MOD_CONTROL, MOD_SHIFT | MOD_CONTROL}) {
        const int id = kKey + static_cast<int>(held);
        UnregisterHotKey(hub_, id);
        if (!key || (held & mods_)) continue;
        const bool got = RegisterHotKey(hub_, id, mods_ | held | MOD_NOREPEAT, key);
        if (!held) (got ? key_ = key, taken : taken = true);
    }
    if (window_.view.panel.taken == taken) return;
    window_.view.panel.taken = taken;
    window_.refresh();
}

// What the settings say about the map.
void App::say() {
    Panel& panel = window_.view.panel;
    panel.picked = picked_;
    panel.found = seen_.map.clock ? seen_.map.clock->title() : seen_.map.known ? L"No Clock For This Map" : L"";
    panel.blind = seen_.blind;
    window_.refresh();
}

// Something else is in front, or the screen has changed.
void App::look() {
    sight_ = Sight::now();
    const bool open = window_.handle() && GetForegroundWindow() == window_.handle();
    if (open && !open_) hidden_ = false;
    open_ = open;
    if (!sight_.game) detector_.forget();
    detector_.watch(sight_.open ? sight_.game : nullptr, !sight_.visible);
    overlay_.within(sight_.area);
    bindKey();
    update();
    // Behind other windows it can be covered or uncovered without another one coming to the front.
    if (sight_.game && !sight_.front) SetTimer(hub_, kLook, 500, nullptr);
}

void App::update() {
    const Clock* show = picked_ >= 0 ? &clocks()[picked_] : seen_.map.clock;
    if (open_ && !show) {
        // something to look at while it is being set up
        static const Clock* sample = [] {
            for (const Clock& c : clocks())
                if (c.name == L"Suffocation Pit" && c.layout == 2) return &c;
            return clocks().empty() ? nullptr : &clocks().front();
        }();
        show = sample;
    }
    // out of the way in the game's menus, unless it was picked there
    const bool away = !open_ && (!sight_.visible || (seen_.menu && (picked_ < 0 || !early_)));
    overlay_.show(hidden_ || away ? nullptr : show, open_);
}
}  // namespace

int WINAPI wWinMain(_In_ HINSTANCE instance, _In_opt_ HINSTANCE, _In_ PWSTR line, _In_ int) {
    constexpr wchar_t kBehind[] = L"--behind ";
    if (const wchar_t* at = wcsstr(line, kBehind)) return lookBehind(at + std::size(kBehind) - 1);
    const HANDLE one = CreateMutexW(nullptr, FALSE, L"Local\\MugClock");
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        // it is running already: that one opens its settings
        if (const HWND other = FindWindowW(kHub, nullptr)) {
            DWORD process = 0;
            GetWindowThreadProcessId(other, &process);
            AllowSetForegroundWindow(process);
            PostMessageW(other, kOpen, 0, 0);
        }
        return 0;
    }
    if (FAILED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED))) return 1;
    const int result = app.run(instance, wcsstr(line, L"--quiet") != nullptr);
    CoUninitialize();
    if (one) CloseHandle(one);
    return result;
}
