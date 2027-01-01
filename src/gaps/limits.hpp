// what every gamemode can do. nothing here is looked up, all of it is flown in the simulation of the Pathfinder
#pragma once
#include "solve.hpp"
#include <numeric>
#include <optional>

namespace eut {
using namespace genie;

inline constexpr char const* kModes[] = {"Cube", "Ship", "Ball", "UFO", "Wave", "Robot", "Spider", "Swing"}; // like sim::Mode
inline constexpr float kSpeeds[] = {.7f, .9f, 1.1f, 1.3f, 1.6f};
inline constexpr char const* kSpeedNames[] = {"0.5x", "1x", "2x", "3x", "4x"};
inline constexpr double kLeastTps = 240, kMaxTps = 1000000; // the game does not run slower or faster

enum Kind { Blocks, Spikes, ShortSlopes, LongSlopes }; // what a gap is made of
inline constexpr char const* kKinds[] = {"Blocks", "Spikes", "Short slopes", "Long slopes"};
inline float riseOf(int kind) { return kind == ShortSlopes ? 1.f : kind == LongSlopes ? .5f : 0.f; } // height by length

struct Setup {
    int mode = sim::Wave, speed = 1;
    bool mini = false;
    double tps = 240;
    bool operator==(Setup const&) const = default;
    bool flies() const { return player().flies(); }
    double forward() const { auto const p = player(); return p.speed * sim::speedOf(p.speed).x * 60; } // units per second
    sim::Player player() const {
        sim::Player p;
        p.mode = static_cast<sim::Mode>(mode), p.mini = mini, p.speed = kSpeeds[speed], p.wide = p.side();
        return p;
    }
    // half of what has to fit between two things. the wave dies when its middle touches a block, all others slide along them.
    // slopes push all of the player away from their slanted side, so straight up it is more,
    // and they already pull in a flying one that holds when it is still one unit away. the wave dies from that
    float half(int kind) const { return (kind || mode != sim::Wave ? player().side() : 3.f) * .5f * std::hypot(1.f, riseOf(kind)) + (riseOf(kind) && mode == sim::Wave ? .5f : 0); }
};

class Flight { // nothing around but the ground
public:
    explicit Flight(Setup const& setup, double tps, float y, double seconds) {
        w.objects.emplace_back();
        int const frames = static_cast<int>(seconds * 240) + 2;
        for (int t = 0; t < frames; t++) w.frames.push_back({.x = static_cast<float>(t * setup.forward() / 240)});
        w.sub = 1;
        for (auto& f : w.frames) f.dt = static_cast<float>(60 / tps);
        s.p[0] = setup.player();
        s.p[0].y = s.p[0].lastY = y;
        s.freeCamera = true, s.height = 1e6f; // no ceiling
        s.p[0].ground = s.p[0].ground2 = y < 91 + s.p[0].side() * .5f;
    }
    sim::Player const& tick(bool hold) { sim::Sim(w, s).tick(hold); return s.p[0]; }
    sim::State s;
    sim::World w;
};

struct Limits {
    double up = 0, down = 0;                // the fastest it gets, units per second
    double height = 0, length = 0, air = 0; // of the highest jump, in seconds
};
inline Limits limitsOf(Setup const& setup) {
    Limits l;
    constexpr double tps = 960; // exact enough, and the numbers per tick are for the rate in `setup`
    if (setup.flies()) {
        for (bool hold : {true, false}) {
            Flight f(setup, tps, 50000, 3);
            for (int t = 0; t < 2 * tps; t++) {
                bool const click = setup.mode == sim::Ufo ? hold && t % 2 : setup.mode == sim::Swing ? hold && !t : hold;
                double const y = f.s.p[0].y, moved = (f.tick(click).y - y) * tps;
                l.up = std::max(l.up, moved), l.down = std::max(l.down, -moved);
            }
        }
        if (setup.mode != sim::Ufo) return l;
    }
    float const from = setup.mode == sim::Ufo ? 50000.f : 90 + setup.player().side() * .5f;
    Flight f(setup, tps, from, 6);
    f.tick(false);
    float const begin = f.s.p[0].x, y0 = f.s.p[0].y;
    for (int t = 0; t < 5 * tps; t++) {
        auto const& p = f.tick(setup.mode == sim::Robot || t < 4);
        l.height = std::max<double>(l.height, p.y - y0);
        if (setup.mode == sim::Ball || setup.mode == sim::Spider) return {}; // they only change the side
        if (t > 8 && p.y <= y0 + .01f) { l.air = (t + 1) / tps, l.length = p.x - begin; break; }
    }
    return l;
}

// how much a flying one goes up and down at least while it holds its height
inline double wobble(Setup const& setup, double tps, int kind = Blocks) {
    if (setup.mode == sim::Wave) { // in halves of what it goes forward: how much it gets closer to the upper and the lower side in one tick
        int const rise = static_cast<int>(2 * riseOf(kind)), up = (setup.mini ? 4 : 2) - rise, down = (setup.mini ? 4 : 2) + rise;
        return up ? (up + down - std::gcd(up, down)) * .5 * setup.forward() / tps : 0; // or it just holds
    }
    double best = 1e9;
    for (double ahead : {.5, 1., 1.5, 2., 3., 4.}) { // looks that many ticks ahead
        Flight f(setup, tps, 5000, 2);
        double lo = 1e9, hi = -1e9;
        int const settle = static_cast<int>(tps), all = settle + static_cast<int>(tps / 2);
        for (int t = 0; t < all && hi - lo < best; t++) {
            double off[2];
            for (bool hold : {false, true}) {
                auto s = f.s;
                sim::Sim(f.w, s).tick(hold);
                off[hold] = std::abs(s.p[0].y + (s.p[0].y - f.s.p[0].y) * ahead - 5000);
            }
            double const y = f.tick(off[1] < off[0]).y;
            if (t >= settle) lo = std::min(lo, y), hi = std::max(hi, y);
        }
        best = std::min(best, hi - lo);
    }
    return best;
}
// the lowest gap it can stay inside of at the rate of `setup`
inline bool steers(Setup const& setup, int kind) { return setup.mode == sim::Wave || (setup.flies() && kind == Spikes); } // or it slides along
inline double leastGap(Setup const& setup, int kind) {
    return 2 * setup.half(kind) + (steers(setup, kind) ? std::max(.001, wobble(setup, setup.tps, kind)) : 0);
}
// The rate that takes, 0 = no rate is enough. A wave needs up to twice as much when it comes in at a bad height
inline double tpsOf(Setup const& setup, double gap, int kind) {
    double const room = gap - 2 * setup.half(kind);
    if (room < 1e-4) return room > -1e-4 && !steers(setup, kind) ? kLeastTps : 0;
    if (setup.mode == sim::Wave) { double const rate = std::ceil(wobble(setup, 1, kind) / room); return rate > kMaxTps ? 0 : std::max(kLeastTps, rate); }
    if (!steers(setup, kind) || wobble(setup, kLeastTps) <= room) return kLeastTps;
    double low = kLeastTps, high = low;
    // shortcut: only up to 15360, more takes too long to fly. the wave is the only one that ever needed that
    do low = high, high *= 2; while (high <= 15360 && wobble(setup, high) > room);
    if (high > 15360) return 0;
    while (high - low > std::max(1., low * .01)) { double const middle = std::round((low + high) / 2); (wobble(setup, middle) <= room ? high : low) = middle; }
    return high;
}

struct Edge {
    sim::Rect box;
    bool deadly;
    float rise = 0; // of its slanted side, by unit
    bool top = false; // that one looks down
    float slanted(float x) const { return (rise > 0 ? box.y0 : box.y1) + (x - box.x0) * rise; }
    float upper(float x) const { return rise && !top ? slanted(x) : box.y1; }
    float lower(float x) const { return rise && top ? slanted(x) : box.y0; }
};
struct Gap { float lo, hi, x0, x1; int kind; float rise = 0; /* lo and hi are at x0, both go up by that */ };
inline int kindOf(Edge const& a, Edge const& b) {
    float const rise = std::max(std::abs(a.rise), std::abs(b.rise));
    return rise > .75f ? ShortSlopes : rise ? LongSlopes : a.deadly || b.deadly ? Spikes : Blocks;
}
// the smallest free height between two of these with something above and below the same place
inline std::optional<Gap> tightest(std::vector<Edge> all) {
    std::sort(all.begin(), all.end(), [](auto& a, auto& b) { return a.box.y0 < b.box.y0; });
    std::optional<Gap> best;
    for (size_t i = 0; i < all.size(); i++) for (size_t k = i + 1; k < all.size(); k++) {
        auto &a = all[i], &b = all[k];
        Gap g{0, 0, std::max(a.box.x0, b.box.x0), std::min(a.box.x1, b.box.x1), kindOf(a, b)};
        if (g.x1 <= g.x0 + .01f) continue;
        float const left = b.lower(g.x0) - a.upper(g.x0), right = b.lower(g.x1) - a.upper(g.x1), at = left <= right + .01f ? g.x0 : g.x1, middle = (g.x0 + g.x1) / 2;
        if (std::abs(left - right) < .01f) g.rise = (a.upper(g.x1) - a.upper(g.x0)) / (g.x1 - g.x0);
        g.lo = a.upper(at), g.hi = b.lower(at);
        if (g.hi <= g.lo || (best && best->hi - best->lo <= g.hi - g.lo)) continue;
        bool const filled = std::any_of(all.begin(), all.end(), [&](auto& o) { return &o != &a && &o != &b && o.box.x0 <= g.x0 && o.box.x1 >= g.x1 && o.lower(middle) < b.lower(middle) - .001f && o.upper(middle) > a.upper(middle) + .001f; });
        if (!filled) best = g;
    }
    return best;
}

// a way through a piece of the level, and the lowest rate that has one
struct Found { double tps = 0; std::vector<std::array<float, 3>> path; /* x, y, held */ int clicks = 0; };
inline Found findWay(sim::World const& w, sim::State const& s, int until, std::atomic<bool> const& stop) {
    sim::Solver::Options o;
    o.threads = std::clamp(static_cast<int>(std::thread::hardware_concurrency()) - 2, 1, 24);
    o.many = o.aside = true;
    Found out;
    out.tps = sim::leastTps(w, s, until, 240, kMaxTps, o, stop, &s, until);
    if (!out.tps) return out;
    // the same search again, this time to keep the way
    if (!sim::fits(w, s, until, 240, out.tps, o, 2e8, stop, &out.path)) return {};
    for (size_t i = 1; i < out.path.size(); i++) out.clicks += out.path[i][2] > out.path[i - 1][2];
    return out;
}

} // namespace eut
