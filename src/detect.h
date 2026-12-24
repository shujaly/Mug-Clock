#pragma once
#include "behind.h"
#include "follow.h"
#include "reader.h"
#include <condition_variable>
#include <mutex>
#include <thread>

// Where the game is on the screen.
struct Sight {
    HWND game = nullptr;
    bool open = false;        // its window has a picture, even if others cover it
    bool front = false;       // it has the keyboard
    bool visible = false;     // it can be seen, whether it has the keyboard or not
    RECT area{};              // its picture, or the main screen while it isn't running

    static Sight now();
};

// Looks at the game on the screen.
class GameEyes final : public Follow::Eyes {
public:
    HWND window = nullptr;
    RECT game{};                                 // where its picture is on the screen
    bool blind = false;                          // there was something to read, but this Windows cannot read it
    Follow::Pointer pointer() override;
    Follow::Shot look() override;
    Match readOpening() override;
    Match readDetails() override;
    // Other windows lie on top of it, or no longer do.
    void cover(bool on);
    // Whether that leaves anything to look at.
    bool able() const { return !covered_ || behind_.able(); }
    // Lets go of everything that is only needed for looking.
    void rest();

private:
    Image part_;
    Letters letters_;
    Grey clear_;
    Reader reader_;
    Behind behind_;
    bool covered_ = false;

    Match read(int looks);
};

// Reads the map's name off the screen when a match begins, and notices when somebody is in a menu.
class Detector {
public:
    struct State {
        Match map;
        bool menu = false;
        bool blind = false;                       // this Windows cannot read English
    };

    // Sends `message` to `window` whenever something is different, or the game is somewhere else on the screen.
    void start(HWND window, UINT message);
    void stop();
    // The game's window, and whether others cover it. Null while it has no picture: then nothing at all runs.
    void watch(HWND game, bool covered);
    // The game was closed.
    void forget();
    State state();

private:
    std::thread thread_;
    std::mutex lock_;
    std::condition_variable wake_;
    HWND window_ = nullptr, game_ = nullptr;
    UINT message_ = 0;
    bool covered_ = false, stop_ = false, forget_ = false;
    State state_;

    void run();
};
