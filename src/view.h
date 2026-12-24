#pragma once
#include "settings.h"
#include <functional>

// What the settings show besides the settings themselves.
struct Panel {
    Settings settings;
    int picked = -1;       // the clock that was chosen by hand, in `clocks()`; -1 is automatic
    std::wstring found;    // the map that was read off the screen
    bool blind = false;    // Windows cannot read what is there
    bool startup = false;
    bool taken = false;    // the key belongs to another program
};

// The inside of the settings window: where things are, how they look, and what the mouse and the keyboard do to them. It knows
// nothing of a window, so that it can be drawn into a file and tried out there.
class View {
public:
    static constexpr float kWide = 456, kTall = 446;
    Panel panel;
    bool active = true;

    std::function<void()> changed;          // `panel.settings`
    std::function<void(int)> pick;          // -1 for automatic
    std::function<void(bool)> startup;
    std::function<void(bool)> listening;    // it waits for a key to be pressed: the old one must not act meanwhile
    std::function<void()> close, quit;

    void draw(Image& to, float scale);
    // Moves on by so many seconds. False when all has come to rest.
    bool tick(float seconds);

    bool move(Pt p);   // whether that changed anything
    void leave();
    void press(Pt p);
    void release(Pt p);
    void wheel(Pt p, float notches);
    // False where the key means nothing here.
    bool key(UINT key, UINT mods);
    void type(wchar_t c);
    // Whatever was being typed is taken as it is, and lists are closed.
    void settle();
    // As if nobody had touched it yet.
    void reset();

    // It waits for the key that shows and hides the clock.
    bool listens() const { return listening_; }
    // The window can be moved by this place.
    bool empty(Pt p) const { return at(p) == None; }
    bool types(Pt p) const;

private:
    enum Id : int {
        None, Shut, Map, MapClear, Look0, Look1, Look2, Colour0, Colour7 = Colour0 + 7, Size, SizeField, Clear, ClearField, Place0, Place1, Place2, Place3, Key, KeyClear, Named, Startup, Quit, List, Row0,
        Rows = 16, Count = Row0 + Rows
    };

    Id over_ = None, held_ = None, focus_ = None;
    bool ring_ = false;                     // the focus is shown once the keyboard is used
    bool open_ = false, listening_ = false;
    bool refused_ = false;                  // the key that was pressed is not a good one
    Id typing_ = None;                      // the field that is typed in
    bool fresh_ = false;                    // nothing was typed yet, so it still shows what is set
    std::wstring typed_;
    std::vector<int> rows_;
    int mark_ = 0;
    float scroll_ = 0, scrollTo_ = 0;
    float light_[Count]{};                  // how far each has lit up under the mouse
    float look_ = -1, place_ = -1;          // where the plates are
    float turn_ = 0;
    bool settled_ = false;
    Image pane_;
    float paneTall_ = 0, paneScale_ = 0;

    Box box(int id) const;
    Id at(Pt p) const;
    Box list() const;
    int corner() const;
    float shown(Id field) const;
    void set(Id slider, float value);
    void slide(float x);
    void choose(int id);
    void opened(bool on);
    void filter();
    void take(int row);
    void listen(bool on);
    void step(int by);
    void enter(Id field);
    void reveal();
};
