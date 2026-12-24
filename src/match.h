#pragma once
#include "clock.h"

// Finding maps by their names: in the search field, and in what was read off the screen.

// Lower-case letters and digits, with one space between words. Signs are gone and letters have lost their accents.
std::wstring fold(std::wstring_view s);

struct Match {
    const Clock* clock = nullptr;   // null too where the map is known but has no clock
    bool known = false;             // a map's name was there
    bool certain = false;           // name and realm were read without a doubt, so once is enough
    bool operator==(const Match&) const = default;
};

// Looks for the name of a map in text that may have letters missing or mistaken for others.
Match matchMap(const std::vector<std::wstring>& lines);
