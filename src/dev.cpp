// Only in the development build: draws things into files, so that nothing has to be shown on the screen to look at it.
#include "behind.h"
#include "clock.h"
#include "picture.h"
#include "text.h"
#include "match.h"
#include "view.h"
#include <cstdio>
#include <objbase.h>
#include <thread>

int look(int argc, wchar_t** argv);      // in dev_look.cpp
int replay(int argc, wchar_t** argv);
int memory(int argc, wchar_t** argv);
int live(int argc, wchar_t** argv);
int behind(int argc, wchar_t** argv);

static double ms() {
    static LARGE_INTEGER f{};
    if (!f.QuadPart) QueryPerformanceFrequency(&f);
    LARGE_INTEGER t;
    QueryPerformanceCounter(&t);
    return 1000.0 * t.QuadPart / f.QuadPart;
}

// dev view <out.png> <scale> [step ...] [+ step ...]: the settings window after some clicks and keys, one picture for each "+".
static int view(int argc, wchar_t** argv) {
    const float scale = static_cast<float>(_wtof(argv[3]));
    std::vector<Image> tiles;
    for (int i = 4; i <= argc; ++i) {
        View v;
        v.pick = [](int which) { std::printf("  pick %d\n", which); };
        v.changed = [&] {
            const Settings& s = v.panel.settings;
            std::printf("  look %d colour %d size %.0f transparency %.0f place %.2f %.2f key %s\n", static_cast<int>(s.style.look), s.style.colour, s.size, s.style.transparency * 100, s.place.x, s.place.y,
                        narrow(keyName(s.key, s.mods)).c_str());
        };
        v.startup = [](bool on) { std::printf("  startup %d\n", on); };
        v.listening = [](bool on) { std::printf("  listening %d\n", on); };
        v.close = [] { std::puts("  close"); };
        v.quit = [] { std::puts("  quit"); };
        v.tick(0);
        for (; i < argc && wcscmp(argv[i], L"+"); ++i) {
            const std::wstring a = argv[i];
            const size_t k = a.find(L':');
            const std::wstring what = a.substr(0, k), with = k == a.npos ? L"" : a.substr(k + 1);
            const size_t comma = with.find(L',');
            const Pt p{static_cast<float>(_wtof(with.c_str())), comma == with.npos ? 0.f : static_cast<float>(_wtof(with.c_str() + comma + 1))};
            if (what == L"move") v.move(p);
            else if (what == L"press") v.press(p);
            else if (what == L"release") v.release(p);
            else if (what == L"click") { v.move(p); v.press(p); v.release(p); }
            else if (what == L"wheel") v.wheel(p, 1);
            else if (what == L"wheeldown") v.wheel(p, -1);
            else if (what == L"key") v.key(static_cast<UINT>(p.x), static_cast<UINT>(p.y));
            else if (what == L"type") for (wchar_t c : with) v.type(c);
            else if (what == L"found") v.panel.found = with;
            else if (what == L"blind") v.panel.blind = true;
            else if (what == L"picked") v.panel.picked = static_cast<int>(p.x);
            else if (what == L"taken") v.panel.taken = true;
            else if (what == L"dim") v.active = false;
            else if (what == L"startup") v.panel.startup = true;
            else if (what == L"unnamed") v.panel.settings.style.name = false;
            else if (what == L"look") v.panel.settings.style.look = static_cast<Look>(static_cast<int>(p.x));
            else if (what == L"place") v.panel.settings.place = {p.x, p.y};
            else if (what == L"settle") for (int n = 0; n < 200 && v.tick(0.016f); ++n) {}
            else std::printf("what is %s?\n", narrow(a).c_str());
        }
        Image t;
        const double a = ms();
        v.draw(t, scale);
        const double b = ms();
        v.draw(t, scale);
        std::printf("%dx%d, first %.2f ms, then %.2f ms\n", t.w, t.h, b - a, ms() - b);
        tiles.push_back(std::move(t));
    }
    const int gap = static_cast<int>(24 * scale);
    Image sheet((tiles[0].w + gap) * static_cast<int>(tiles.size()) + gap, tiles[0].h + 2 * gap);
    for (size_t i = 0, n = static_cast<size_t>(sheet.w) * sheet.h; i < n; ++i) sheet.px[i] = 0xFF2B2F36u;
    for (size_t i = 0; i < tiles.size(); ++i) lay(sheet, tiles[i], gap + (tiles[0].w + gap) * static_cast<int>(i), gap);
    std::printf("%dx%d %s\n", sheet.w, sheet.h, writePng(sheet, argv[2]) ? "written" : "NOT written");
    return 0;
}

// dev icon <folder>: the program's icon in all its sizes, for tools/make_icon.py.
static int icon(const std::wstring& folder) {
    for (int size : {16, 20, 24, 32, 40, 48, 64, 128, 256}) {
        Image out(size, size);
        Canvas c(out);
        const float s = static_cast<float>(size), m = s / 2;
        const bool tile = size >= 40;
        if (tile) {
            c.fill(Path::rect({0, 0, s, s}, s * 0.22f), rgb(0x1D1E22));
            c.fill(Path::frame({0, 0, s, s}, s * 0.22f, std::max(1.f, s / 128)), white(12));
        } else {
            c.fill(Path::circle({m, m}, m), rgb(0x17181B));
        }
        const float r = tile ? s * 0.30f : m, ring = tile ? s * 0.062f : std::max(1.6f, s * 0.095f), hand = tile ? s * 0.07f : std::max(2.f, s * 0.12f);
        c.fill(Path::frame({m - r, m - r, 2 * r, 2 * r}, r, ring), rgb(0xEDEEF0));
        const float reach = (r - ring) * 0.62f / std::sqrt(2.f);
        c.fill(Path::line({{m - reach * 0.12f, m + reach * 0.12f}, {m + reach, m - reach}}, hand, false, true), rgb(0xF8D14F));
        if (!writePng(out, folder + L"\\" + std::to_wstring(size) + L".png")) return 1;
    }
    return 0;
}

// dev match <file>: what map every line stands for. Tabs divide what was read into lines.
static int match(const wchar_t* file) {
    FILE* f = nullptr;
    if (_wfopen_s(&f, file, L"rt, ccs=UTF-8")) return 1;
    wchar_t line[1024];
    std::vector<std::vector<std::wstring>> texts;
    while (fgetws(line, 1024, f)) {
        texts.push_back({L""});
        for (const wchar_t* c = line; *c && *c != L'\n'; ++c) {
            if (*c == L'\t') texts.back().emplace_back();
            else texts.back().back().push_back(*c);
        }
    }
    fclose(f);
    const double from = ms();
    std::vector<Match> found(texts.size());
    std::vector<std::thread> workers;
    for (size_t k = 0; k < 4; ++k)
        workers.emplace_back([&, k] {
            for (size_t i = k; i < texts.size(); i += 4) found[i] = matchMap(texts[i]);
        });
    for (std::thread& w : workers) w.join();
    std::fprintf(stderr, "%d lines, %.3f ms each\n", static_cast<int>(texts.size()), 4 * (ms() - from) / std::max<size_t>(texts.size(), 1));
    std::string all;
    for (const Match& m : found) {
        const std::wstring title = m.clock ? m.clock->title() : m.known ? L"(no clock)" : L"-";
        char text[256];
        const int n = WideCharToMultiByte(CP_UTF8, 0, title.data(), static_cast<int>(title.size()), text, 256, nullptr, nullptr);
        all += std::string(text, n) + (m.certain ? "\t1\n" : "\t0\n");
    }
    DWORD done;
    WriteFile(GetStdHandle(STD_OUTPUT_HANDLE), all.data(), static_cast<DWORD>(all.size()), &done, nullptr);
    return 0;
}

int wmain(int argc, wchar_t** argv) {
    if (argc == 3 && !wcscmp(argv[1], L"--behind")) return lookBehind(argv[2]);
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    if (argc == 3 && !wcscmp(argv[1], L"icon")) return icon(argv[2]);
    if (argc == 3 && !wcscmp(argv[1], L"match")) return match(argv[2]);
    if (argc >= 4 && !wcscmp(argv[1], L"view")) return view(argc, argv);
    if (argc >= 3 && !wcscmp(argv[1], L"look")) return look(argc, argv);
    if (argc >= 4 && !wcscmp(argv[1], L"replay")) return replay(argc, argv);
    if (argc >= 3 && !wcscmp(argv[1], L"memory")) return memory(argc, argv);
    if (argc >= 3 && !wcscmp(argv[1], L"live")) return live(argc, argv);
    if (argc >= 4 && !wcscmp(argv[1], L"behind")) return behind(argc, argv);
    if (argc < 7) { std::puts("dev <back.png|-> <out.png> <height> <transparency> <columns> <look:colour,...> <map[:floor]>..."); return 1; }
    const float height = static_cast<float>(_wtof(argv[3])), see = static_cast<float>(_wtof(argv[4]));
    const int columns = _wtoi(argv[5]);
    std::vector<Style> styles;
    for (wchar_t* p = argv[6]; *p;) {
        Style s;
        s.look = static_cast<Look>(wcstol(p, &p, 10));
        if (*p == L':') s.colour = wcstol(p + 1, &p, 10);
        if (*p == L':') s.name = wcstol(p + 1, &p, 10) != 0;
        s.transparency = see;
        styles.push_back(s);
        if (*p == L',') ++p; else break;
    }
    std::vector<Image> tiles;
    for (int i = 7; i < argc; ++i) {
        std::wstring want = argv[i];
        int floor = 0;
        if (auto k = want.find(L':'); k != want.npos) { floor = _wtoi(want.c_str() + k + 1); want.resize(k); }
        for (const Clock& c : clocks()) {
            if (want != L"*" && c.title() != want) continue;
            for (const Style& s : styles) {
                Image t;
                const double a = ms();
                if (!drawClock(c, floor, s, height, t)) std::printf("failed: %s\n", narrow(c.title()).c_str());
                const double b = ms();
                std::printf("%-40s look %d colour %d  %dx%d  %.2f ms\n", narrow(c.title()).c_str(), static_cast<int>(s.look), s.colour, t.w, t.h, b - a);
                tiles.push_back(std::move(t));
            }
        }
    }
    int cellW = 0, cellH = 0;
    for (auto& t : tiles) { cellW = std::max(cellW, t.w); cellH = std::max(cellH, t.h); }
    cellW += 24;
    cellH += 24;
    const int rows = (static_cast<int>(tiles.size()) + columns - 1) / columns;
    Image sheet(cellW * columns, cellH * rows), back;
    const bool pictured = wcscmp(argv[1], L"-") != 0 && readPicture(argv[1], cellH * rows, back);
    for (int y = 0; y < sheet.h; ++y)
        for (int x = 0; x < sheet.w; ++x) sheet.row(y)[x] = pictured ? (back.row(y)[x % back.w] | 0xFF000000u) : 0xFF3A4038u;
    for (size_t i = 0; i < tiles.size(); ++i) {
        const float strength = styles[i % styles.size()].look == Look::Fog ? 1 - see : 1;
        lay(sheet, tiles[i], cellW * static_cast<int>(i % columns) + (cellW - tiles[i].w) / 2, cellH * static_cast<int>(i / columns) + (cellH - tiles[i].h) / 2, strength);
    }
    std::printf("%dx%d %s\n", sheet.w, sheet.h, writePng(sheet, argv[2]) ? "written" : "NOT written");
}
