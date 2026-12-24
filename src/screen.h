#pragma once
#include "raster.h"

// Looking at the game: where it says what map it is, and how to make that easy to read.

// One byte a pixel, topmost row first.
struct Grey {
    int w = 0, h = 0;
    std::vector<uint8_t> px;
    void make(int width, int height) { w = width; h = height; px.resize(static_cast<size_t>(w) * h); }
    uint8_t* row(int y) { return px.data() + static_cast<size_t>(y) * w; }
    const uint8_t* row(int y) const { return px.data() + static_cast<size_t>(y) * w; }
};

bool copyScreen(const RECT& part, Image& out);

// A match opens with a shot of the player between two black bars. It has the map's name at the lower left, a thin line under it, and
// then its realm. This is that corner of the game's picture, with some of the lower bar.
RECT openingPart(const RECT& game);
// Its first row below the names.
int textEnd(const RECT& game);
// Whether `part`, copied from there, shows such a shot. It goes by the bar, and what is right above it. That takes no time at all.
bool isOpening(const Image& part, const RECT& game);
// Whether nothing at all is to be seen in it, as on a loading screen.
bool isBlack(const Image& part);

// "Match details", which is on the Tab key, says realm and map in the middle near the bottom.
RECT detailsPart(const RECT& game);

// Finds the letters in a picture: they are light, thin and stay where they are, while what is behind them moves.
class Letters {
public:
    void clear() { looks_ = 0; }
    // Another look at the same place. Rows from `end` on are left out.
    void add(const Image& part, int end);
    // Black letters on white, from what stayed the same in the last `looks` of them. `screen` is the height of the game's picture.
    // False if there weren't that many.
    bool draw(int looks, int screen, Grey& out);

private:
    static constexpr int kKept = 3;
    Grey kept_[kKept], least_, ground_, edge_, work_;
    int looks_ = 0;
};
