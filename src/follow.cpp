#include "follow.h"

namespace {
constexpr int kStep = 250;                       // from one look at the pointer to the next
constexpr int kKeen = 5;                         // while no map is known. That is every tick of the clock, as a tap on the Tab key opens the match details for 50 ms
constexpr int kQuick = 100;                      // while the name is there: some players cover it with a menu of ReShade right away
constexpr int kLook = 240;                       // from one look at the screen to the next,
constexpr int kSlow = 1000;                      // when no match is likely to begin,
constexpr int kDoubtful = 500, kRare = 2000;     // and when a map is known, but another one may come
constexpr int64_t kMenu = 2000;                  // a look at the match details is shorter than that
constexpr int64_t kBack = 500;                   // and who comes back to a match loses the pointer sooner than that
constexpr int64_t kPlay = 60'000;                // so long without a pointer means that the match goes on
constexpr int64_t kDoubt = 8'000;                // so long in menus means that the match could be over,
constexpr int64_t kOver = 30'000;                // that it is if nobody was looking meanwhile,
constexpr int64_t kGone = 180'000;               // and that it is in any case
constexpr int64_t kUnseen = 3'000;               // between two looks: something may have been missed
constexpr int64_t kLate = 180'000;               // a match that begins has begun by then, and whoever has a mouse has moved it
constexpr int64_t kDetails = 10'000;             // so long after the pointer came up it may be there for the match details
constexpr int64_t kFade = 60;                    // and those can still be seen for a moment when it is gone
constexpr int kReads = 40;                       // of one opening shot
constexpr int64_t kSettled = 40'000;             // no other match begins this soon after one
constexpr int64_t kLeaving = 20'000;             // whoever leaves a match sees a loading screen this soon after the last menu
}  // namespace

// Sure at once, or the same twice in a row.
bool Follow::take(const Match& read) {
    const bool sure = read.known && (read.certain || (guess_.known && guess_.clock == read.clock));
    guess_ = read;
    if (!sure) return false;
    map = read;
    guess_ = {};
    menus_ = 0;
    doubt_ = false;
    return true;
}

int Follow::step(Eyes& eyes, int64_t now) {
    // Time away from the game counts as what was there before, but not the time in our own settings.
    const int64_t passed = last_ < 0 ? 0 : now - last_;
    const bool menus = pointer_ && trusted_ && !ours_;
    if (last_ < 0) since_ = now;
    if (menus) menus_ += passed;
    last_ = now;
    const Pointer pointer = eyes.pointer();
    ours_ = pointer == Pointer::Ours;
    const bool away = ours_ || pointer == Pointer::Elsewhere;
    if (!away) {
        if (const bool shows = pointer == Pointer::Shown; shows != pointer_) {
            if (pointer_ && now - since_ >= kMenu) closed_ = now;
            pointer_ = shows;
            since_ = now;
            if (shows || !details_) guess_ = {};
            details_ |= shows;
            back_ = away_;
        }
        (pointer_ ? mouse_ : trusted_) = true;
    }
    away_ = away;
    const int64_t stays = now - since_;
    if (menus_ >= kDoubt) doubt_ = true;
    if (menus_ >= kGone || (menus_ >= kOver && menus && passed >= kUnseen)) map = {};
    if (!pointer_ && stays >= kPlay) menus_ = 0;
    if (!pointer_ && stays >= kLate) doubt_ = mouse_ = false;
    menu = pointer_ && trusted_ && stays >= (back_ ? kBack : kMenu);

    // The match details have the name too. They are read even if a map is known, so that they can put it right.
    const bool keen = !map.known;
    if (stays >= (pointer_ ? kDetails : kFade)) details_ = false;
    if (details_ && !away && now - read_ >= std::max<int64_t>(keen ? kKeen : kStep, stays / (keen ? 5 : 2))) {
        read_ = now;
        if (take(eyes.readDetails())) {
            details_ = false;
            return kStep;
        }
    }
    const int step = keen && !away && (details_ || !pointer_) ? kKeen : kStep;
    // Other than that, nothing but the pointer is looked at until the match could be over, if it is one that tells.
    const bool leaving = !pointer_ && now - closed_ < kLeaving;
    if (map.known && (now - begun_ < kSettled || (mouse_ && trusted_ && !doubt_ && !leaving))) return step;
    // Before a match every look counts: it may begin at any moment, and its name can be gone a second later.
    const bool late = pointer == Pointer::Hidden ? stays >= kLate : stays >= 10 * kLate;
    if (now - looked_ < (map.known ? leaving ? kLook : doubt_ ? kDoubtful : kRare : late ? kSlow : reads_ ? 0 : kLook)) return step;
    looked_ = now;
    const Shot shot = eyes.look();
    if (shot == Shot::Opening) {
        details_ = false;
        black_ = 0;
        if (reads_ >= kReads) return kStep;
        ++reads_;
        if (!take(eyes.readOpening())) return map.known ? kStep : kQuick;
        begun_ = now;
        if (pointer_) {
            menu = false;
            // Whoever is away now has left the menus behind, and is in one again if there is a pointer after coming back.
            // If it is there right now, in an opening shot, it is no sign of a menu.
            trusted_ = away;
            if (away) {
                pointer_ = false;
                since_ = now;
            }
        }
        return kStep;
    }
    reads_ = 0;
    // There is no loading screen in a match, only between two of them.
    black_ = shot == Shot::Black ? black_ + 1 : 0;
    if (black_ && (doubt_ || (leaving && black_ > 1))) map = {};
    return step;
}
