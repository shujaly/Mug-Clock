// Only in the development build: lets the detector look at saved pictures of the game.
#include "detect.h"
#include "picture.h"
#include "reader.h"
#include <atomic>
#include <cstdio>
#include <filesystem>
#include <map>
#include <mutex>
#include <objbase.h>
#include <psapi.h>
#include <thread>

namespace {
double ms() {
    static LARGE_INTEGER f{};
    if (!f.QuadPart) QueryPerformanceFrequency(&f);
    LARGE_INTEGER t;
    QueryPerformanceCounter(&t);
    return 1000.0 * t.QuadPart / f.QuadPart;
}

void cut(const Image& from, const RECT& r, Image& to) {
    to.make(r.right - r.left, r.bottom - r.top);
    for (int y = 0; y < to.h; ++y) std::copy_n(from.row(y + r.top) + r.left, to.w, to.row(y));
}

std::string say(const Match& m) { return !m.known ? "-" : (m.clock ? narrow(m.clock->title()) : "(no clock)") + (m.certain ? " (certain)" : ""); }

std::vector<std::filesystem::path> pictures(int argc, wchar_t** argv, int from) {
    std::vector<std::filesystem::path> all;
    for (int i = from; i < argc; ++i) {
        if (!std::filesystem::is_directory(argv[i])) { all.emplace_back(argv[i]); continue; }
        for (const auto& e : std::filesystem::directory_iterator(argv[i]))
            if (e.is_regular_file()) all.push_back(e.path());
    }
    std::sort(all.begin(), all.end());
    return all;
}
}  // namespace

// dev look <opening|details|any|pairs> <out.png|-> <picture or folder>...: what is read from each picture. "opening" reads those with
// the shot at the beginning of a match, "any" reads the same place in all of them. "pairs" takes two pictures in a row as two looks at
// the same shot. <out.png> gets what the reader is given for the first.
int look(int argc, wchar_t** argv) {
    const bool details = !wcscmp(argv[2], L"details"), any = !wcscmp(argv[2], L"any"), pairs = !wcscmp(argv[2], L"pairs");
    const auto files = pictures(argc, argv, 4);
    std::vector<std::string> said(files.size());
    std::atomic<size_t> next{0};
    std::atomic<int> openings{0}, read{0};
    std::mutex lock;
    double cleaning = 0, reading = 0, checking = 0;
    std::vector<std::thread> workers;
    for (int k = 0; k < std::min<int>(3, static_cast<int>(files.size())); ++k)
        workers.emplace_back([&] {
            CoInitializeEx(nullptr, COINIT_MULTITHREADED);
            Reader reader;
            for (size_t i; (i = next++) < files.size();) {
                if (pairs && i % 2) continue;
                Image whole, part;
                if (!readPicture(files[i].wstring(), 0, whole)) { said[i] = "?"; continue; }
                const RECT game{0, 0, whole.w, whole.h};
                cut(whole, details ? detailsPart(game) : openingPart(game), part);
                const double a = ms();
                const bool begins = !details && isOpening(part, game);
                const double b = ms();
                openings += begins;
                if (!details && !any && !begins) { said[i] = "."; std::lock_guard hold(lock); checking += b - a; continue; }
                Letters letters;
                Grey clear;
                letters.add(part, details ? part.h : textEnd(game));
                letters.draw(1, whole.h, clear);
                const double c = ms();
                auto lines = reader.read(clear);
                const double d = ms();
                Match m = matchMap(lines);
                if (pairs && !m.certain && i + 1 < files.size() && readPicture(files[i + 1].wstring(), 0, whole)) {
                    // the same steps as GameEyes takes
                    cut(whole, openingPart(game), part);
                    letters.add(part, textEnd(game));
                    letters.draw(1, whole.h, clear);
                    const auto second = reader.read(clear);
                    const Match alone = matchMap(second);
                    letters.draw(2, whole.h, clear);
                    const auto together = reader.read(clear);
                    const Match both = matchMap(together);
                    const Match now = alone.certain ? alone : both.certain || !alone.known ? both : alone;
                    if (now.certain || (now.known && m.known && now.clock == m.clock)) m = now;
                    else if (now.known || m.known) said[i] = "UNSURE ", m = now.known ? now : m;
                    lines.push_back(L"|");
                    lines.insert(lines.end(), second.begin(), second.end());
                    lines.push_back(L"|");
                    lines.insert(lines.end(), together.begin(), together.end());
                }
                read += m.known;
                said[i] = std::string(begins ? "opening  " : "") + said[i] + say(m) + "  <-";
                for (const auto& l : lines) said[i] += "  [" + narrow(l) + "]";
                std::lock_guard hold(lock);
                checking += b - a;
                cleaning += c - b;
                reading += d - c;
                if (!i && wcscmp(argv[3], L"-")) {
                    Image out(clear.w, clear.h);
                    for (int n = 0; n < clear.w * clear.h; ++n) out.px[n] = 0xFF000000u | clear.px[n] * 0x010101u;
                    writePng(out, argv[3]);
                }
            }
        });
    for (std::thread& w : workers) w.join();
    std::string all;
    for (size_t i = 0; i < files.size(); ++i)
        if (said[i] != "." && !(pairs && i % 2)) all += narrow(files[i].filename().wstring()) + "  " + said[i] + "\n";
    const double n = static_cast<double>(std::max<size_t>(files.size(), 1));
    std::printf("%s%d pictures, %d openings, %d read. Each: check %.2f ms, clean %.2f ms, read %.1f ms\n", all.c_str(), static_cast<int>(files.size()), openings.load(), read.load(), checking / n, cleaning / n, reading / n);
    return 0;
}

// dev replay <folder> <pointer log> [step in ms]: plays what was recorded, and says what the app would have done and when. The pictures are
// named MMDD_HHMMSS_mmm.
int replay(int, wchar_t** argv) {
    struct Then { bool pointer, front; };
    std::map<int64_t, std::filesystem::path> shots;
    std::map<int64_t, Then> pointers;
    wchar_t* folder[] = {argv[2]};
    for (const auto& f : pictures(1, folder, 0)) {
        int day, time, rest;
        if (swscanf_s(f.filename().c_str(), L"%d_%d_%d", &day, &time, &rest) == 3) shots[((time / 10000 * 60 + time / 100 % 100) * 60 + time % 100) * 1000ll + rest] = f;
    }
    if (FILE* log = _wfsopen(argv[3], L"rt", _SH_DENYNO)) {
        int h, m, s, t, state, showing, cursor, game;
        char line[256];
        while (fgets(line, sizeof line, log))
            if (sscanf_s(line, "%d:%d:%d.%d state=%d showing=%d cursor=%d game=%d", &h, &m, &s, &t, &state, &showing, &cursor, &game) == 8) pointers[((h * 60 + m) * 60 + s) * 1000ll + t] = {showing && cursor, game != 0};
        fclose(log);
    }
    if (shots.empty()) return 1;

    struct Recorded : Follow::Eyes {
        const std::map<int64_t, std::filesystem::path>* shots;
        const std::map<int64_t, Then>* pointers;
        int64_t now = 0, loaded = -1;
        int copies = 0, reads = 0;
        Image whole, part;
        Letters letters;
        Reader reader;
        Then then() const {
            auto p = pointers->upper_bound(now);
            return p == pointers->begin() ? Then{false, true} : std::prev(p)->second;
        }
        bool load() {
            auto s = shots->upper_bound(now);
            if (s == shots->begin()) return false;
            --s;
            if (s->first != loaded) { loaded = s->first; readPicture(s->second.wstring(), 0, whole); }
            return whole.h > 0;
        }
        RECT game() const { return {0, 0, whole.w, whole.h}; }
        Follow::Pointer pointer() override { return !then().front ? Follow::Pointer::Elsewhere : then().pointer ? Follow::Pointer::Shown : Follow::Pointer::Hidden; }
        Follow::Shot look() override {
            ++copies;
            if (!load()) return Follow::Shot::Other;
            cut(whole, openingPart(game()), part);
            if (isOpening(part, game())) return Follow::Shot::Opening;
            letters.clear();
            return isBlack(part) ? Follow::Shot::Black : Follow::Shot::Other;
        }
        Match read(int looks) {
            Grey clear;
            if (!letters.draw(looks, whole.h, clear)) return {};
            ++reads;
            const auto lines = reader.read(clear);
            const Match m = matchMap(lines);
            std::printf("    %s  <-", say(m).c_str());
            for (const auto& l : lines) std::printf("  [%s]", narrow(l).c_str());
            std::puts("");
            return m;
        }
        Match readOpening() override {
            letters.add(part, textEnd(game()));
            const Match one = read(1);
            if (one.certain) return one;
            const Match both = read(2);
            return both.certain || !one.known ? both : one;
        }
        Match readDetails() override {
            ++copies;
            if (!load()) return {};
            letters.clear();
            cut(whole, detailsPart(game()), part);
            letters.add(part, part.h);
            const Match m = read(1);
            letters.clear();
            return m;
        }
    } eyes;
    eyes.shots = &shots;
    eyes.pointers = &pointers;
    const int64_t from = shots.begin()->first, to = shots.rbegin()->first + 5000;
    Follow follow;
    std::string was = "?";
    int steps = 0;
    for (int64_t now = from; now < to; ++steps) {
        eyes.now = now;
        const int wait = follow.step(eyes, now);
        const std::string is = say(follow.map) + (follow.menu ? ", in a menu" : "");
        if (is != was) std::printf("%02d:%02d:%06.3f  %s  (%d looks, %d copies, %d reads so far)\n", static_cast<int>(now / 3600000), static_cast<int>(now / 60000 % 60), now % 60000 / 1000.0, is.c_str(), steps, eyes.copies, eyes.reads);
        was = is;
        now += wait;
    }
    std::printf("%.0f s: %d looks, %d copies, %d reads\n", (to - from) / 1000.0, steps, eyes.copies, eyes.reads);
    return 0;
}

// dev memory <picture>: what the reader costs while it is there, and what is left of it afterwards.
int memory(int, wchar_t** argv) {
    auto now = [](const char* when, double took = 0) {
        PROCESS_MEMORY_COUNTERS_EX m{};
        m.cb = sizeof m;
        GetProcessMemoryInfo(GetCurrentProcess(), reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&m), sizeof m);
        std::printf("%-22s private %6.1f MB, in memory %6.1f MB, %7.1f ms\n", when, m.PrivateUsage / 1048576.0, m.WorkingSetSize / 1048576.0, took);
    };
    Image whole, part;
    if (!readPicture(argv[2], 0, whole)) return 1;
    const RECT game{0, 0, whole.w, whole.h};
    cut(whole, openingPart(game), part);
    whole = {};
    now("before");
    std::thread([&] {
        CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        for (int round = 1; round <= 3; ++round) {
            Reader reader;
            Letters letters;
            Grey clear;
            letters.add(part, textEnd(game));
            letters.draw(1, game.bottom, clear);
            const double a = ms();
            reader.able();
            const double b = ms();
            now("ready", b - a);
            for (int i = 0; i < 4; ++i) {
                const double c = ms();
                reader.read(clear);
                now(i ? "read again" : "read", ms() - c);
            }
            reader.rest();
            now("let go");
        }
        CoUninitialize();
    }).join();
    now("thread gone");
    Sleep(1500);
    now("a moment later");
    return 0;
}

namespace {
Detector* watched = nullptr;
void clockTime(const char* what) {
    SYSTEMTIME t;
    GetLocalTime(&t);
    std::printf("%02d:%02d:%02d.%03d  %s\n", t.wHour, t.wMinute, t.wSecond, t.wMilliseconds, what);
    std::fflush(stdout);
}
void CALLBACK fronted(HWINEVENTHOOK, DWORD, HWND, LONG, LONG, DWORD, DWORD) {
    const Sight s = Sight::now();
    if (!s.game) watched->forget();
    watched->watch(s.open ? s.game : nullptr, !s.visible);
    char line[160];
    std::snprintf(line, sizeof line, "game %s%s%s", s.game ? "is there" : "is not there", s.front ? ", in front" : "", s.visible ? ", visible" : s.open ? ", behind others" : "");
    static std::string was;
    if (was != line) clockTime(line);
    was = line;
}
}  // namespace

// dev behind <window> <seconds> [all]: looks at a window that others cover. Says what the detector finds, or everything there is to read.
int behind(int argc, wchar_t** argv) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    const HWND window = reinterpret_cast<HWND>(static_cast<INT_PTR>(_wtoi64(argv[2])));
    const ULONGLONG end = GetTickCount64() + static_cast<ULONGLONG>(_wtof(argv[3]) * 1000);
    if (argc < 5) {
        const HWND hub = CreateWindowExW(0, L"STATIC", L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, nullptr, nullptr);
        Detector detector;
        detector.start(hub, WM_APP);
        detector.watch(window, true);
        clockTime("watching");
        SetTimer(hub, 1, 100, nullptr);
        MSG m;
        while (GetTickCount64() < end && GetMessageW(&m, nullptr, 0, 0) > 0)
            if (m.message == WM_APP) clockTime(say(detector.state().map).c_str());
        detector.stop();
        return 0;
    }
    GameEyes eyes;
    eyes.window = window;
    eyes.cover(true);
    int looks = 0, openings = 0;
    double took = 0, most = 0;
    std::string was;
    while (GetTickCount64() < end) {
        RECT inside{};
        POINT corner{};
        GetClientRect(window, &inside);
        ClientToScreen(window, &corner);
        eyes.game = {corner.x, corner.y, corner.x + inside.right, corner.y + inside.bottom};
        const double a = ms();
        const Follow::Shot shot = eyes.look();
        const double b = ms() - a;
        took += b;
        most = std::max(most, b);
        ++looks;
        openings += shot == Follow::Shot::Opening;
        const std::string now = !eyes.able() ? "cannot look" : shot == Follow::Shot::Opening ? "opening: " + say(eyes.readOpening()) : shot == Follow::Shot::Black ? "black" : "other";
        if (now != was) clockTime(now.c_str());
        was = now;
        Sleep(100);
    }
    std::printf("%d looks, %d openings, %.2f ms each, at most %.1f ms\n", looks, openings, took / looks, most);
    return 0;
}

// dev live <minutes>: the real detector on the real screen. Says what it finds and what it costs, and shows nothing.
int live(int, wchar_t** argv) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    const HWND hub = CreateWindowExW(0, L"STATIC", L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, nullptr, nullptr);
    Detector detector;
    watched = &detector;
    detector.start(hub, WM_APP);
    const HWINEVENTHOOK hook = SetWinEventHook(EVENT_SYSTEM_FOREGROUND, EVENT_SYSTEM_FOREGROUND, nullptr, fronted, 0, 0, WINEVENT_OUTOFCONTEXT);
    fronted(nullptr, 0, nullptr, 0, 0, 0, 0);
    SetTimer(hub, 1, 60'000, nullptr);
    const ULONGLONG end = GetTickCount64() + _wtoi(argv[2]) * 60'000ull;
    MSG m;
    while (GetTickCount64() < end && GetMessageW(&m, nullptr, 0, 0) > 0) {
        if (m.message == WM_APP) {
            const Detector::State s = detector.state();
            clockTime((say(s.map) + (s.menu ? ", in a menu" : "") + (s.blind ? ", cannot read" : "")).c_str());
        }
        if (m.message == WM_TIMER) {
            FILETIME made, gone, kernel, user;
            GetProcessTimes(GetCurrentProcess(), &made, &gone, &kernel, &user);
            PROCESS_MEMORY_COUNTERS_EX mem{};
            GetProcessMemoryInfo(GetCurrentProcess(), reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&mem), sizeof mem);
            char line[120];
            std::snprintf(line, sizeof line, "   so far %.0f ms of processor time, %.1f MB", (static_cast<double>(kernel.dwLowDateTime) + user.dwLowDateTime) / 10000, mem.PrivateUsage / 1048576.0);
            clockTime(line);
        }
        DispatchMessageW(&m);
    }
    UnhookWinEvent(hook);
    detector.stop();
    return 0;
}
