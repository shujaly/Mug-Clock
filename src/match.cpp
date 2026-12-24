#include "match.h"
#include <array>

std::wstring fold(std::wstring_view s) {
    std::wstring apart(s.size() * 3 + 8, 0);   // letters and their accents by themselves
    const int n = s.empty() ? 0 : FoldStringW(MAP_COMPOSITE, s.data(), static_cast<int>(s.size()), apart.data(), static_cast<int>(apart.size()));
    apart.resize(std::max(n, 0));
    std::wstring out;
    for (wchar_t c : apart) {
        if (c < 128 && iswalnum(c)) out.push_back(static_cast<wchar_t>(towlower(c)));
        else if (c == L'\'' || c == L'\u2019' || c == L'`' || c >= 0x300 && c < 0x370) continue;   // nothing stands in for these
        else if (!out.empty() && out.back() != L' ') out.push_back(L' ');
    }
    while (!out.empty() && out.back() == L' ') out.pop_back();
    return out;
}

namespace {
// Letters alone, where those that look the same in the game's capitals are the same.
std::wstring letters(std::wstring_view s) {
    std::wstring bars(s);
    for (wchar_t& c : bars)
        if (c == L'|' || c == L'!' || c == L'[' || c == L']') c = L'i';
    std::wstring out;
    for (wchar_t c : fold(bars)) {
        if (c == L' ') continue;
        out.push_back(c == L'l' || c == L'1' ? L'i' : c == L'0' || c == L'q' ? L'o' : c == L'5' ? L's' : c == L'8' ? L'b' : c);
    }
    return out;
}

int place(wchar_t c) { return c >= L'a' && c <= L'z' ? c - L'a' : c >= L'0' && c <= L'9' ? 26 + c - L'0' : 36; }

// What it costs to take one letter for another.
const std::array<std::array<float, 37>, 37>& mistaken() {
    static const auto table = [] {
        std::array<std::array<float, 37>, 37> t;
        for (int a = 0; a < 37; ++a)
            for (int b = 0; b < 37; ++b) t[a][b] = a == b && a < 36 ? 0.0f : 1.0f;
        for (const wchar_t* alike : {L"odcg", L"efbpr", L"mnhw", L"vyu", L"itj7", L"a4", L"z2", L"kx"})
            for (const wchar_t* x = alike; *x; ++x)
                for (const wchar_t* y = alike; *y; ++y)
                    if (*x != *y) t[place(*x)][place(*y)] = 0.5f;
        return t;
    }();
    return table;
}
float missing(wchar_t c) { return c == L'i' ? 0.6f : 1; }

struct Spot {
    float cost = 1e9f;              // 0 when it stands there as it is
    int from = 0, to = 0;
};

// Where `name` stands in `text`, as far as it does.
Spot findIn(const std::wstring& name, const std::wstring& text) {
    const auto& table = mistaken();
    struct Cell { float cost; int from; };
    thread_local std::vector<Cell> row;
    row.assign(name.size() + 1, {});
    for (size_t i = 1; i <= name.size(); ++i) row[i].cost = row[i - 1].cost + missing(name[i - 1]);
    Spot best{row.back().cost, 0, 0};
    for (int at = 0; at < static_cast<int>(text.size()); ++at) {
        const auto& letter = table[place(text[at])];
        const float extra = missing(text[at]);
        Cell corner = row[0];
        row[0] = {0, at + 1};       // it may begin at any letter
        for (size_t i = 1; i <= name.size(); ++i) {
            const Cell above = row[i];
            const float across = corner.cost + letter[place(name[i - 1])], along = above.cost + extra, down = row[i - 1].cost + missing(name[i - 1]);
            row[i] = across <= along && across <= down ? Cell{across, corner.from} : along <= down ? Cell{along, above.from} : Cell{down, row[i - 1].from};
            corner = above;
        }
        if (row.back().cost < best.cost) best = {row.back().cost, row.back().from, at + 1};
    }
    return best;
}

struct Name {
    std::wstring letters, realm;
    const Clock* clock;
};

// Badham Preschool is the one map whose layouts have a number on the screen, from I to V. 0 if it can't be read.
constexpr wchar_t kNumbered[] = L"badhampreschooi";
int numberOf(const std::vector<std::wstring>& lines) {
    for (const std::wstring& l : lines) {
        const std::wstring text = letters(l);
        const Spot spot = findIn(kNumbered, text);
        if (spot.cost > 4) continue;
        const std::wstring number = text.substr(spot.to);
        for (int n = 0; n < 5; ++n)
            if (constexpr const wchar_t* kNumbers[] = {L"i", L"ii", L"iii", L"iv", L"v"}; number == kNumbers[n]) return n + 1;
    }
    return 0;
}

const std::vector<Name>& names() {
    static const std::vector<Name> all = [] {
        std::vector<Name> v;
        for (const Clock& c : clocks()) {
            if (c.layout > 1) continue;   // the game says the same for both, and public matches only have the first
            v.push_back({letters(c.name), letters(c.realm), &c});
        }
        return v;
    }();
    return all;
}
}  // namespace

Match matchMap(const std::vector<std::wstring>& lines) {
    std::wstring text;
    for (const std::wstring& l : lines) text += letters(l);
    if (text.size() < 5) return {};

    const std::vector<Name>& all = names();
    std::vector<Spot> spots(all.size());
    int first = -1;
    float rate = 1e9f, other = 1e9f;
    for (size_t i = 0; i < all.size(); ++i) {
        spots[i] = findIn(all[i].letters, text);
        const float r = spots[i].cost / all[i].letters.size();
        // of two that fit equally well the longer one says more
        if (first < 0 || r < rate - 1e-4f || (r < rate + 1e-4f && all[i].letters.size() > all[first].letters.size())) {
            first = static_cast<int>(i);
            rate = r;
        }
    }
    if (first < 0) return {};
    const Name& best = all[first];
    for (size_t i = 0; i < all.size(); ++i)
        if (all[i].clock != best.clock) other = std::min(other, spots[i].cost);

    // its realm, somewhere else in the text: "Autohaven" alone could pass for "Gas Heaven"
    for (int i = spots[first].from; i < spots[first].to; ++i) text[i] = L'#';
    const float realm = findIn(best.realm, text).cost / best.realm.size();
    const bool placed = realm <= 0.25f;
    // "The Game" could be part of anything, so its realm has to be there as well
    const float most = best.letters.size() < 9 ? (placed ? 0.2f : realm <= 0.45f ? 0.05f : -1.0f) : placed ? 0.34f : 0.2f;
    if (rate > most || other - spots[first].cost < 0.9f) return {};
    if (best.letters.starts_with(kNumbered)) {
        // thin letters make the difference, so once is not enough here
        const int number = numberOf(lines);
        return {number == 1 ? best.clock : nullptr, number > 0, false};
    }
    return {best.clock, true, rate <= 0.08f && realm <= 0.12f};
}
