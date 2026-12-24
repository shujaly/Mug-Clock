#pragma once
#include "match.h"

// Follows the game from one look to the next: is somebody playing, and on which map? How the looks are done is up to `Eyes`, so that
// all of this can be tried out with pictures.
class Follow {
public:
    enum class Pointer { Hidden, Shown, Elsewhere, Ours };   // the last two while another window has the keyboard, or our settings
    enum class Shot { Other, Black, Opening };               // a loading screen, and the opening shot of a match

    struct Eyes {
        virtual ~Eyes() = default;
        virtual Pointer pointer() = 0;           // the game hides it while somebody plays
        virtual Shot look() = 0;                 // what the game shows
        virtual Match readOpening() = 0;         // what map it is, from the shot that look() has just seen
        virtual Match readDetails() = 0;         // the same from "match details"
    };

    Match map;                                   // what is being played
    bool menu = false;                           // somebody is in a menu, or the match is over

    // `now` in milliseconds. Says after how many of them it wants to look again.
    int step(Eyes& eyes, int64_t now);
    // The game is gone.
    void reset() { *this = {}; }

private:
    int64_t last_ = -1, since_ = 0;              // the look before, and the first one with the pointer as it is
    int64_t looked_ = 0, read_ = 0;              // when it last looked at more than the pointer, and for the match details
    int64_t begun_ = 0, closed_ = 0;             // when a match began, and when a menu was closed
    int64_t menus_ = 0;                          // how long there have been menus since the last stretch of play
    bool pointer_ = false, trusted_ = false;     // it showed; and it was hidden before, so that this means something
    bool ours_ = false, away_ = false;           // our settings had the keyboard, or any other window
    bool back_ = false;                          // somebody came from there when the pointer changed
    bool mouse_ = false;                         // there is a pointer now and then. With a controller there never is
    bool doubt_ = false;                         // the next match may have begun
    bool details_ = false;                       // the match details may be there, and have not been read yet
    int reads_ = 0, black_ = 0;                  // how often this opening shot was read, and how many looks in a row were black
    Match guess_;

    bool take(const Match& read);
};
