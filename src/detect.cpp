#include "detect.h"

namespace {
// The game is known by its window alone. Its process is left untouched.
HWND findGame() {
    for (HWND w = nullptr; (w = FindWindowExW(nullptr, w, L"UnrealWindow", nullptr)) != nullptr;) {
        wchar_t title[32]{};
        InternalGetWindowText(w, title, 32);
        if (!wcsncmp(title, L"DeadByDaylight", 14) && IsWindowVisible(w)) return w;
    }
    return nullptr;
}

bool ours(HWND window) {
    DWORD process = 0;
    return GetWindowThreadProcessId(window, &process) && process == GetCurrentProcessId();
}

// Nothing lies on top of it but windows of our own, at least not in the middle or halfway to the corners.
bool uncovered(HWND game, const RECT& area) {
    const LONG w = area.right - area.left, h = area.bottom - area.top;
    for (const auto [x, y] : {std::pair{2, 2}, {1, 1}, {3, 1}, {1, 3}, {3, 3}}) {
        const HWND there = GetAncestor(WindowFromPoint({area.left + w * x / 4, area.top + h * y / 4}), GA_ROOT);
        if (there != game && !ours(there)) return false;
    }
    return true;
}
}  // namespace

Sight Sight::now() {
    Sight s;
    s.area = {0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN)};
    s.game = findGame();
    if (!s.game || IsIconic(s.game)) return s;
    RECT inside{};
    POINT corner{};
    if (!GetClientRect(s.game, &inside) || !ClientToScreen(s.game, &corner) || inside.right < 320 || inside.bottom < 240) return s;
    s.area = {corner.x, corner.y, corner.x + inside.right, corner.y + inside.bottom};
    s.open = true;
    s.front = GetForegroundWindow() == s.game;
    s.visible = s.front || uncovered(s.game, s.area);
    return s;
}

Follow::Pointer GameEyes::pointer() {
    if (const HWND front = GetForegroundWindow(); front != window) return ours(front) ? Follow::Pointer::Ours : Follow::Pointer::Elsewhere;
    CURSORINFO c{sizeof c};
    return GetCursorInfo(&c) && (c.flags & CURSOR_SHOWING) && c.hCursor ? Follow::Pointer::Shown : Follow::Pointer::Hidden;
}

void GameEyes::cover(bool on) {
    covered_ = on;
    if (!on) behind_.close();
}

Follow::Shot GameEyes::look() {
    const RECT corner = openingPart(game);
    const bool seen = covered_ ? behind_.copy(window, corner, part_) : copyScreen(corner, part_);
    if (seen && isOpening(part_, game)) return Follow::Shot::Opening;
    letters_.clear();
    return seen && isBlack(part_) ? Follow::Shot::Black : Follow::Shot::Other;
}

Match GameEyes::read(int looks) {
    if (!letters_.draw(looks, game.bottom - game.top, clear_)) return {};
    blind = !reader_.able();
    return matchMap(reader_.read(clear_));
}

Match GameEyes::readOpening() {
    letters_.add(part_, textEnd(game));
    const Match now = read(1);
    if (now.certain) return now;
    // What is behind the letters may be in their way. It has moved since the look before.
    const Match both = read(2);
    return both.certain || !now.known ? both : now;
}

Match GameEyes::readDetails() {
    letters_.clear();
    if (!copyScreen(detailsPart(game), part_)) return {};
    letters_.add(part_, part_.h);
    const Match now = read(1);
    letters_.clear();
    return now;
}

void GameEyes::rest() {
    behind_.close();
    reader_.rest();
    letters_ = {};
    clear_ = {};
    part_ = {};
}

void Detector::start(HWND window, UINT message) {
    window_ = window;
    message_ = message;
    thread_ = std::thread([this] { run(); });
}

void Detector::stop() {
    {
        std::lock_guard hold(lock_);
        stop_ = true;
    }
    wake_.notify_all();
    if (thread_.joinable()) thread_.join();
}

void Detector::watch(HWND game, bool covered) {
    {
        std::lock_guard hold(lock_);
        if (game == game_ && covered == covered_) return;
        game_ = game;
        covered_ = covered;
    }
    wake_.notify_all();
}

void Detector::forget() {
    {
        std::lock_guard hold(lock_);
        forget_ = true;
    }
    wake_.notify_all();
}

Detector::State Detector::state() {
    std::lock_guard hold(lock_);
    return state_;
}

void Detector::run() {
    Follow follow;
    GameEyes eyes;
    RECT place{};
    std::unique_lock hold(lock_);
    int wait = 0;
    while (!stop_) {
        const HWND game = game_;
        const bool covered = covered_;
        const auto news = [&] { return stop_ || forget_ || game_ != game || covered_ != covered; };
        if (game && eyes.able()) wake_.wait_for(hold, std::chrono::milliseconds(wait), news);
        else wake_.wait(hold, news);
        if (stop_) break;
        if (forget_) follow.reset();
        forget_ = false;
        const HWND now = game_;
        eyes.cover(covered_);
        hold.unlock();

        wait = 250;
        const Match before = follow.map;
        RECT inside{};
        POINT corner{};
        if (now && eyes.able() && GetClientRect(now, &inside) && ClientToScreen(now, &corner) && inside.right >= 640 && inside.bottom >= 480) {
            eyes.window = now;
            eyes.game = {corner.x, corner.y, corner.x + inside.right, corner.y + inside.bottom};
            wait = follow.step(eyes, static_cast<int64_t>(GetTickCount64()));
        }
        const bool blind = eyes.blind;
        if (!now || follow.map != before) eyes.rest();

        hold.lock();
        if (follow.map != state_.map || follow.menu != state_.menu || blind != state_.blind || (now && !EqualRect(&eyes.game, &place))) {
            state_ = {follow.map, follow.menu, blind};
            place = eyes.game;
            PostMessageW(window_, message_, 0, 0);
        }
    }
}
