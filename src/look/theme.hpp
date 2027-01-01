// The colors that everything of Geostudio has. They change with the settings, whoever shows them looks at `revision`
#pragma once
#include <Geode/Geode.hpp>

namespace look {
using namespace cocos2d;

struct Base { std::string name; ccColor3B card, dark, field, line, button, text, faint, off; };
struct Accent { std::string name; ccColor3B color, soft; };
std::vector<Base> const& bases();
std::vector<Accent> const& accents();

inline ccColor3B kCard, kDark, kField, kLine, kButton, kText, kFaint, kOff; // of the base
inline ccColor3B kAccent, kSoft; // what is chosen, and its second color
inline ccColor3B kStrong; // titles and values on a card
inline ccColor3B kOn; // what is written on the accent
inline ccColor3B kGood, kWarn, kBad, kYellow;
inline constexpr ccColor3B kWhite{255, 255, 255}; // the same in every theme
inline float glass = .94f; // how solid the parts are that lie over the level
inline bool moves = true;
inline int revision = 0;

void load();

// a second color that goes well with any first one: a bit further round the wheel
inline ccColor3B beside(ccColor3B c) {
    float const hi = std::max({c.r, c.g, c.b}), lo = std::min({c.r, c.g, c.b}), d = hi - lo;
    if (d < 1) return {static_cast<GLubyte>(c.r * .75f), static_cast<GLubyte>(c.g * .75f), static_cast<GLubyte>(c.b * .75f)}; // grey has none
    float const h = (hi == c.r ? (c.g - c.b) / d + 6 : hi == c.g ? (c.b - c.r) / d + 8 : (c.r - c.g) / d + 10) - .7f;
    auto f = [&](float n) { float const k = std::fmod(n + h, 6.f); return static_cast<GLubyte>(hi - d * std::clamp(std::min(k, 4 - k), 0.f, 1.f)); };
    return {f(5), f(3), f(1)};
}
inline ccColor3B mix(ccColor3B a, ccColor3B b, float t) { auto f = [t](int x, int y) { return static_cast<GLubyte>(x + (y - x) * t); }; return {f(a.r, b.r), f(a.g, b.g), f(a.b, b.b)}; }
} // namespace look
