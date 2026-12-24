#pragma once
#include "raster.h"

// The clocks: what is on them, and how they are drawn.

struct Clock {
    struct Item {
        enum Kind : uint8_t { Number, Words, Line, Thing } kind;
        int8_t floor = -1;        // on all of them
        uint8_t n = 0;            // the number; what thing it is
        uint8_t shape = 0;        // 0 a rectangle, 1 one with round corners, 2 an ellipse
        bool closed = false, stroke = true, filled = false;
        uint8_t fill = 0;         // 1 an area of its own, 2 where nobody can go
        float x = 0, y = 0, w = 0, h = 0, size = 0, turn = 0;
        std::wstring text;
        std::vector<Pt> points;
    };
    struct Floor {
        std::wstring name;
        std::vector<Pt> edge;
    };
    std::wstring name, realm;
    int layout = 0;               // 1 or 2 where the map has two. Public matches only have the first
    std::vector<Floor> floors;
    std::vector<Item> items;

    std::wstring title() const { return layout > 1 ? name + L" " + std::to_wstring(layout) : name; }
};

// All there are, by name.
const std::vector<Clock>& clocks();

// The first two are drawn here, the last one shows the pictures of Fog Companion's pack.
enum class Look { Original, Outline, Fog };

struct Style {
    Look look = Look::Original;
    int colour = 0;               // in `kColours`; 0 is the look's own
    float transparency = 0.5f;    // 0 to 1
    bool name = true;             // the map's name is on it
    bool operator==(const Style&) const = default;
};

struct Colour {
    uint32_t shown;               // in the settings
    float hue;                    // in degrees, as in OKLCH
    float strength;               // how colourful, 1 is as much as in the pack
};
// The look's own, blue, teal, green, amber, red, pink and grey.
constexpr Colour kColours[] = {
    {0x8579B4, 0, 1}, {0x5B8FD0, 255, 1.15f}, {0x3FA3A3, 195, 1}, {0x6BA35B, 140, 1.15f}, {0xC9963A, 78, 1.35f}, {0xCB6461, 24, 1.5f}, {0xC4709F, 350, 1.3f}, {0x8C9099, 260, 0},
};

// How tall a clock is at 100 % on a screen that is `screen` pixels high.
inline float standardHeight(int screen) { return screen * 0.236f; }

// Draws one floor. `height` is in pixels; the width follows from the map.
bool drawClock(const Clock& clock, int floor, const Style& style, float height, Image& out);
