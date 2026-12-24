#pragma once
#include "clock.h"

// Where a clock stands: 0 is the left or upper end of its room on the screen, 1 the right or lower one.
struct Place {
    float x = 1, y = 0;
    bool operator==(const Place&) const = default;
};

constexpr float kSmallest = 50, kLargest = 250;

struct Settings {
    Style style;
    float size = 100;            // percent
    Place place;
    UINT key = VK_F8, mods = 0;  // shows and hides the clock; no key at 0
    bool operator==(const Settings&) const = default;

    static Settings load();
    void save() const;
};

// Whether Windows starts this copy of the program when somebody signs in. It is a shortcut in the user's Startup folder.
bool startsWithWindows();
bool startWithWindows(bool on);

std::wstring keyName(UINT key, UINT mods);
