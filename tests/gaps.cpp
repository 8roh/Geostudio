// clang++ -std=c++23 -O2 tests/gaps.cpp -o gaps && ./gaps
#include "../src/gaps/limits.hpp"
#include <cstdio>
#include <cstdlib>
#define CHECK(x) do { if (!(x)) { std::printf("FAILED line %d: %s\n", __LINE__, #x); std::exit(1); } } while (0)
using namespace eut;

int main() {
    auto near = [](double a, double b, double by) { return std::abs(a - b) <= by; };
    for (int mode = 0; mode < 8; mode++) for (bool mini : {false, true}) {
        Setup const s{mode, 1, mini};
        auto const l = limitsOf(s);
        std::printf("%-6s %-4s size %.1f  up %.1f down %.1f /s  jump %.1f high %.1f long %.3f s  gap %.3f blocks %.3f spikes\n", kModes[mode], mini ? "mini" : "", s.player().side(), l.up, l.down, l.height, l.length, l.air, leastGap(s, false), leastGap(s, true));
    }
    Setup const wave{};
    CHECK(near(wave.forward(), 311.58, .1));
    auto const up = limitsOf(wave);
    CHECK(near(up.up, wave.forward(), 2) && near(up.down, wave.forward(), 2)); // 45 degrees
    CHECK(near(limitsOf({sim::Wave, 1, true}).up, 2 * wave.forward(), 4));
    auto const cube = limitsOf({sim::Cube, 1});
    CHECK(cube.height > 60 && cube.height < 75 && cube.length > 105 && cube.length < 140); // two blocks and a bit, around four long
    CHECK(limitsOf({sim::Robot, 1}).height > cube.height && limitsOf({sim::Cube, 1, true}).height < cube.height);
    // misery: a mini wave at half speed between blocks that are 3.02 apart
    Setup misery{sim::Wave, 0, true};
    double const rate = tpsOf(misery, 3.02, false);
    std::printf("misery: %.0f tps\n", rate);
    CHECK(rate > 20000 && rate < 30000);
    misery.tps = rate;
    CHECK(near(leastGap(misery, false), 3.02, .001));
    CHECK(tpsOf(misery, 2.9, false) == 0 && tpsOf(wave, 40, true) == 240);
    CHECK(tpsOf({sim::Ship, 1}, 29, true) == 0 && tpsOf({sim::Cube, 1}, 30, true) == 240);
    // finds the gap, not the free room above
    auto const gap = tightest({{{0, 0, 30, 30}, false}, {{0, 33.5f, 30, 60}, true}, {{0, 90, 30, 120}, false}, {{40, 31, 70, 60}, false}});
    CHECK(gap && near(gap->lo, 30, 1e-4) && near(gap->hi, 33.5, 1e-4) && gap->kind == Spikes);
    CHECK(!tightest({{{0, 0, 30, 30}, false}}));

    // the way through a gap like that
    sim::World w;
    w.objects.resize(3), w.end = 1000, w.heights.assign(12, {300});
    for (int i : {1, 2}) {
        auto& o = w.objects[i];
        float const y = i == 1 ? 15 : 618.1f; // 600 high, there is no way around
        o.id = i, o.flags = sim::Extended, o.x = o.lastX = 215, o.y = o.lastY = y, o.box = {200, y - 300, 230, y + 300};
    }
    w.nearby = {1, 2}, w.rects = {w.objects[1].box, w.objects[2].box}, w.ids = {1, 2};
    for (int t = 0; t < 300; t++) w.frames.push_back({.solids = 2, .x = t * 1.2983f});
    sim::State s;
    s.freeCamera = true, s.height = 1000;
    s.p[0] = wave.player(), s.p[0].y = 310;
    std::atomic<bool> const stop = false;
    auto const found = findWay(w, s, 200, stop);
    std::printf("gap of 3.1: %.0f tps, %d clicks, a formula says %.0f\n", found.tps, found.clicks, tpsOf(wave, 3.1, false));
    CHECK(found.tps > 960 && found.tps < 4 * tpsOf(wave, 3.1, false) && found.clicks > 2);
    for (auto [x, y, held] : found.path) CHECK(x < 200 || x > 230 || (y > 316 && y < 317.2f));

    // tunnels of slopes. a normal wave goes up a short one just like that, a small one has to click
    CHECK(tpsOf(wave, 15.2, ShortSlopes) == 240 && tpsOf(wave, 15.1, ShortSlopes) == 0 && near(leastGap(wave, ShortSlopes), 15.143, .001) && tpsOf(wave, leastGap(wave, ShortSlopes), ShortSlopes) == 240);
    for (int kind : {ShortSlopes, LongSlopes}) {
        float const wide = kind == ShortSlopes ? 30 : 60;
        std::vector<Edge> edges;
        auto tunnel = [&](float height) {
            sim::World t;
            t.objects.resize(1), t.end = 1000, t.heights.assign(20, {300});
            edges.clear();
            auto put = [&](sim::Rect box, int slope) {
                auto& o = t.objects.emplace_back();
                o.id = static_cast<uint32_t>(t.objects.size() - 1), o.type = slope ? sim::Slope : sim::Solid, o.slope = static_cast<uint8_t>(slope), o.flags = sim::Extended | (slope ? sim::Uphill : 0);
                o.box = box, o.x = o.lastX = (box.x0 + box.x1) / 2, o.y = o.lastY = (box.y0 + box.y1) / 2;
                t.nearby.push_back(o.id), t.rects.push_back(slope ? box.scaled(2, 2) : box), t.ids.push_back(o.id);
                edges.push_back({box, false, slope ? riseOf(kind) : 0, o.top()});
            };
            for (int i = 0; i < 3; i++) { // slopes come first in a frame
                float const x = 200 + wide * i, y = 300 + 30.f * i;
                put({x, y, x + wide, y + 30}, 7), put({x, y + height, x + wide, y + height + 30}, 6);
            }
            for (int i = 0; i < 3; i++) put({200 + wide * i, -300, 200 + wide * (i + 1), 300 + 30.f * i}, 0), put({200 + wide * i, 330 + 30.f * i + height, 200 + wide * (i + 1), 1500}, 0);
            for (int f = 0; f < 480; f++) t.frames.push_back({.others = 6, .solids = 6, .x = f * 1.2983f});
            return t;
        };
        for (bool mini : {false, true}) for (double room : {-.1, .2, .5}) { // steered as well as it gets, from ten heights
            Setup const setup{sim::Wave, 1, mini};
            double const gap = 2 * setup.half(kind) + room, needs = room > 0 ? tpsOf(setup, gap, kind) : 20000, up = (mini ? 2 : 1) - riseOf(kind);
            auto good = [&](double tps) {
                int const sub = sim::subOf(tps);
                auto const part = sim::resampled(tunnel(static_cast<float>(gap)), 0, 478, tps / sub / 240, sub);
                int through = 0;
                for (int from = 0; from < 10; from++) {
                    sim::State q;
                    q.freeCamera = true, q.height = 1000, q.p[0] = setup.player();
                    auto& p = q.p[0];
                    while (part.frames[q.frame].x < 208) q.frame++;
                    auto low = [&] { return 300 + (p.x - 200) * riseOf(kind) + setup.half(kind) - .5; };
                    p.x = p.lastX = part.frames[q.frame].x, p.y = p.lastY = static_cast<float>(low() + std::max(0., room) * (from + .5) / 10);
                    while (!q.dead && p.x < 195 + 3 * wide) sim::Sim(part, q).tick(p.y - low() + up * setup.forward() / tps < room - 1e-4);
                    through += !q.dead;
                }
                return through;
            };
            int const below = good(std::max(240., .9 * needs)), above = good(1.6 * needs);
            std::printf("%s %s, %.2f high: %.0f tps, %d and %d of 10\n", kKinds[kind], mini ? "mini" : "", gap, needs, below, above);
            CHECK(room < 0 ? !below && !above : above == 10 && (needs == 240 || !below));
        }
        tunnel(12);
        auto const g = tightest(edges);
        CHECK(g && g->kind == kind && near(g->hi - g->lo, 12, .001) && near(g->rise, riseOf(kind), 1e-4));
    }
    std::puts("all good");
}
