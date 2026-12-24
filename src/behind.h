#pragma once
#include "raster.h"

// The game's picture while other windows cover it, from the screen capture that is part of Windows 11. That needs the graphics driver,
// which is many times as large as everything else here, so a second copy of this program does it. It leaves as soon as nobody has
// asked for a few seconds.
class Behind {
public:
    Behind() = default;
    Behind(const Behind&) = delete;
    Behind& operator=(const Behind&) = delete;
    ~Behind() { close(); }

    // `part` of the screen as if nothing covered `window`. False while there is no picture yet.
    bool copy(HWND window, const RECT& part, Image& out);
    // False once it has turned out that this Windows does not let anybody look.
    bool able() const { return able_; }
    void close();

private:
    struct Shared;
    HANDLE process_ = nullptr, memory_ = nullptr, ask_ = nullptr, done_ = nullptr;
    Shared* shared_ = nullptr;
    HWND window_ = nullptr;
    size_t room_ = 0;              // for so many pixels
    int silent_ = 0;               // so many questions without an answer
    int failed_ = 0;               // so many copies that could not do it, one after another
    bool able_ = true;

    bool open(HWND window, size_t pixels);
    friend int lookBehind(const wchar_t* name);
};

// What the second copy does. `name` is what the first one calls the memory that both of them use.
int lookBehind(const wchar_t* name);
