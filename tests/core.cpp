// Tests of the Studio without the game: clang++ -std=c++23 -O2 tests/core.cpp -o core && ./core
#include "../src/studio/core.hpp"
#include <chrono>
#include <cstdio>
#include <random>
using namespace studio;

static int failed = 0;
static void check(bool ok, std::string const& what) { if (!ok) failed++, std::printf("FAIL: %s\n", what.c_str()); }
static std::mt19937 rng(7);
static float rnd(float a, float b) { return std::uniform_real_distribution<float>(a, b)(rng); }

static Image paint(std::vector<Piece> p, int w, int h) { // what the game would show
    std::stable_sort(p.begin(), p.end(), [](auto& a, auto& b) { return a.order < b.order; });
    Image on(w, h);
    for (auto& o : p) {
        Shape s;
        s.kind = o.kind == Piece::Circle ? Shape::Ellipse : o.kind == Piece::Square ? Shape::Rect : Shape::Path;
        if (o.kind == Piece::Triangle) s.loops = {{{-.5f, -.5f}, {.5f, -.5f}, {-.5f, .5f}}};
        s.at = o.at, s.fill = o.color;
        draw(on, s);
    }
    return on;
}
static double apart(Image const& a, Image const& b) { // the middle difference per pixel, 0 to 255
    double sum = 0;
    for (size_t i = 0; i < a.px.size(); i++) { auto x = a.px[i], y = b.px[i]; sum += std::abs(x.r * x.a - y.r * y.a) / 255. + std::abs(x.g * x.a - y.g * y.a) / 255. + std::abs(x.b * x.a - y.b * y.a) / 255.; }
    return sum / 3 / a.px.size();
}
static float area(Loop const& l) { float a = 0; for (size_t i = 0, k = l.size() - 1; i < l.size(); k = i++) a += cross(l[k], l[i]); return std::abs(a / 2); }
static float area(std::vector<std::array<Vec, 3>> const& t) { float a = 0; for (auto& x : t) a += std::abs(cross(x[1] - x[0], x[2] - x[0])) / 2; return a; }

static Image photo(int w, int h) { // soft and hard edges, noise
    Image i(w, h);
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
        i.at(x, y) = toColor({std::fmod(x * 1.3f + y * .4f, 360.f), .3f + .6f * y / h, .5f + .4f * std::sin(x * .05f) * std::cos(y * .07f)});
        if (std::hypot(x - w * .5f, y - h * .5f) < h * .25f) i.at(x, y) = {250, 220, 40};
        if (x < 20 && y < 20) i.at(x, y).a = 0;
    }
    return i;
}

int main() {
    for (int i = 0; i < 2000; i++) { // colors there and back
        Color const c{static_cast<uint8_t>(rng()), static_cast<uint8_t>(rng()), static_cast<uint8_t>(rng())};
        Color const d = toColor(toHsv(c));
        check(alike(c, d, 1), "hsv");
    }
    for (int i = 0; i < 500; i++) { // affine and its inverse, and the way the game writes it
        Affine const m{rnd(-5, 5), rnd(-5, 5), rnd(-5, 5), rnd(-5, 5), rnd(-50, 50), rnd(-50, 50)};
        if (std::abs(m.det()) < .5f) continue;
        Vec const p{rnd(-9, 9), rnd(-9, 9)};
        check(distance((*m.inverse())(m(p)), p) < .01f, "inverse");
        auto const t = transform(m, 30);
        // like cocos builds its matrix
        float const rx = -t.rotationX * kPi / 180, ry = -t.rotationY * kPi / 180;
        Vec const sprite{p.x * 30, -p.y * 30}; // y goes up in there
        Vec const at{t.x + std::cos(ry) * t.scaleX * sprite.x - std::sin(rx) * t.scaleY * sprite.y, t.y + std::sin(ry) * t.scaleX * sprite.x + std::cos(rx) * t.scaleY * sprite.y};
        Vec const want = m(p);
        check(distance(at, {want.x, -want.y}) < .01f, "transform of the game");
    }
    { // covered pixels
        Image i(20, 20);
        Shape s;
        s.kind = Shape::Rect, s.at = {4.5f, 0, 0, 3, 7.25f, 8.5f}, s.fill = {255, 0, 0};
        draw(i, s);
        double sum = 0;
        for (auto c : i.px) sum += c.a / 255.;
        check(std::abs(sum - 13.5) < .05, "area of a drawn rectangle " + std::to_string(sum));
    }
    { // triangles of polygons with holes have the same area
        for (int i = 0; i < 300; i++) {
            Loop l;
            int const n = 3 + rng() % 40;
            for (int k = 0; k < n; k++) { float const a = 2 * kPi * k / n, r = rnd(20, 90); l.push_back({100 + std::cos(a) * r, 100 + std::sin(a) * r}); }
            Loops both{l};
            float want = area(l);
            if (i % 2) { Loop hole; for (int k = 0; k < 7; k++) hole.push_back({100 + std::cos(2 * kPi * k / 7) * 9, 100 + std::sin(2 * kPi * k / 7) * 9}); bool fits = true; for (auto p : hole) for (size_t k = 0; k < l.size(); k++) fits &= inside({l}, p) && distance(p, l[k], l[(k + 1) % l.size()]) > .5f; if (fits) both.push_back(hole), want -= area(hole); }
            auto const t = triangles(both);
            check(std::abs(area(t) - want) < want * .002f + .05f, "triangles " + std::to_string(i) + ": " + std::to_string(area(t)) + " instead of " + std::to_string(want));
            check(t.size() <= l.size() + 9, "not more triangles than needed");
        }
        Loop bow{{0, 0}, {50, 50}, {50, 0}, {0, 50}}; // crosses itself, must just not hang
        triangles({bow});
        Loop same(50, Vec{1, 1});
        check(triangles({same}).empty(), "a point has no triangles");
    }
    { // an svg rectangle with round corners
        auto const f = svg::read(R"x(<svg viewBox="0 0 40 20"><rect x="5" y="5" width="30" height="10" rx="4"/></svg>)x");
        double area = 0;
        if (f.shapes.size() == 1) for (auto& l : f.shapes[0].outline()) for (size_t k = 0; k < l.size(); k++) area += cross(l[k], l[(k + 1) % l.size()]) / 2;
        check(std::abs(std::abs(area) - (300 - (4 - 3.14159265) * 16)) < .5, "round corners of an svg, area " + std::to_string(area));
    }
    { // rectangles repaint the picture exactly
        auto const src = photo(160, 90);
        for (int cell : {1, 3, 4}) for (int colors : {2, 16, 64}) {
            auto const in = fewer(src, cell, colors);
            check(static_cast<int>(in.colors.size()) <= colors, "not more colors than asked");
            auto const t = tiles(in);
            std::vector<uint16_t> on(in.px.size());
            for (auto& r : t) for (int y = r.y; y < r.y + r.h; y++) for (int x = r.x; x < r.x + r.w; x++) on[y * in.w + x] = r.color;
            check(on == in.px, "tiles repaint it, cell " + std::to_string(cell) + ", " + std::to_string(colors) + " colors");
            check(t.size() < in.px.size() * .8, "and are fewer than pixels: " + std::to_string(t.size()) + " of " + std::to_string(in.px.size()));
        }
        Image clear = src;
        for (auto& c : clear.px) if (c.a) c.a = rng() % 2 ? 255 : 128;
        auto const in = fewer(clear, 2, 12);
        std::vector<int> times(in.px.size());
        for (auto& r : tiles(in)) for (int y = r.y; y < r.y + r.h; y++) for (int x = r.x; x < r.x + r.w; x++) times[y * in.w + x]++, check(in.px[y * in.w + x] == r.color, "see-through ones never lie on each other");
        // traced
        auto const few = fewer(src, 1, 6);
        auto const shapes = trace(few, 1, 0, 1);
        Image a(160, 90), b(160, 90);
        for (auto& s : shapes) draw(a, s);
        for (size_t i = 0; i < few.px.size(); i++) if (few.px[i]) b.px[i] = few.colors[few.px[i] - 1];
        check(apart(a, b) < .01, "traced without smoothing is the same: " + std::to_string(apart(a, b)));
        auto const soft = trace(few, 1, .6f, 6);
        Image c(160, 90);
        for (auto& s : soft) draw(c, s);
        size_t n0 = 0, n1 = 0;
        for (auto& s : shapes) for (auto& l : s.loops) n0 += l.size();
        for (auto& s : soft) for (auto& l : s.loops) n1 += l.size();
        check(apart(c, b) < 6 && n1 < n0 / 2, "smoothed is close and simpler: " + std::to_string(apart(c, b)) + ", " + std::to_string(n1) + " of " + std::to_string(n0) + " points");
    }
    { // a document looks the same as its objects
        auto d = Document::fresh(200, 120, 1);
        Stroke stroke(paintable(d, d.layers[0]), {14, 1, 1, {30, 90, 220}});
        for (int i = 0; i <= 40; i++) stroke.to({20.f + i * 4, 60 + 30 * std::sin(i * .3f)});
        auto& v = d.add("Shapes", true);
        Shape s;
        s.kind = Shape::Ellipse, s.at = Affine::move({60, 40}) * Affine::turn(.5f) * Affine::scale(60, 25), s.fill = {240, 60, 90};
        v.shapes.push_back(s);
        s.kind = Shape::Rect, s.at = Affine::move({140, 70}) * Affine{40, 10, -20, 30, 0, 0}, s.fill = {60, 200, 90}, s.stroked = true, s.stroke = {0, 0, 0}, s.width = 5;
        v.shapes.push_back(s);
        s = regular(5, .45f), s.at = Affine::move({100, 85}) * Affine::scale(50, 50), s.fill = {250, 210, 40};
        v.shapes.push_back(s);
        auto const p = pieces(d, {1, 64});
        double const off = apart(paint(p, d.w, d.h), render(d));
        check(off < 1.5, "objects look like the canvas: " + std::to_string(off));
        check(std::count_if(p.begin(), p.end(), [](auto& x) { return x.kind == Piece::Circle; }) >= 5, "an ellipse is one circle");
        // saved and opened again
        auto const data = file::write(d);
        auto const back = file::read(data);
        check(back && file::write(*back) == data && apart(render(*back), render(d)) == 0, "saving and opening");
        for (int i = 0; i < 4000; i++) { // broken files
            std::string bad = data.substr(0, i % 3 ? data.size() : rng() % data.size());
            for (int k = 0; k < 1 + i % 5 && !bad.empty(); k++) bad[rng() % std::min<size_t>(bad.size(), i % 2 ? 200 : bad.size())] = static_cast<char>(rng());
            file::read(bad);
        }
        { // only the changed part drawn again is the same as all of it
            Canvas a, b;
            auto e = d;
            a.compose(e, {0, 0, 1, 1});
            Stroke more(paintable(e, e.layers[0]), {9, .5f, .7f, {200, 10, 90}, false, true});
            Box changed = more.to({30, 100});
            changed.add(more.to({90, 20}));
            a.compose(e, changed), b.compose(e, {});
            check(a.shown.px == b.shown.px, "drawing only what changed");
            check(a.shown.get(140, 60).a && apart(b.shown, render(e)) < .01, "the same as drawn at once, and mirrored");
            auto const all = content(b.shown);
            crop(e, all);
            a.forget();
            a.compose(e, {});
            check(a.shown.w == all.x1 - all.x0 && a.shown.at(10, 10) == b.shown.at(10 + all.x0, 10 + all.y0), "cropping");
        }
        // paint on a layer that was moved
        d.active = 0, d.layers[0].place = Affine::move({10, 5});
        auto const before = render(d);
        paintable(d, d.layers[0]);
        check(apart(before, render(d)) < .3, "a moved layer stays where it is when it gets painted on");
    }
    { // tools
        Image i(50, 50, {255, 255, 255});
        Shape s;
        s.kind = Shape::Rect, s.at = {20, 0, 0, 20, 25, 25}, s.fill = {255, 0, 0};
        draw(i, s);
        check(fill(i, 0, 0, {}, 10) == 2100, "the magic eraser takes the background");
        check(i.at(25, 25) == Color{255, 0, 0} && !i.at(1, 1).a, "and only that");
        check(fill(i, 25, 25, Color{0, 0, 255}, 0) == 400, "the bucket fills the square");
        Stroke e(i, {10, 1, 1, {}, true});
        e.to({25, 25});
        check(!i.at(25, 25).a && i.at(17, 17).a, "the eraser");
        Image half(30, 30);
        Stroke h(half, {10, 1, .5f, {0, 0, 0}});
        h.to({5, 15}), h.to({25, 15}), h.to({5, 15});
        check(std::abs(half.at(15, 15).a - 128) < 3, "a half opacity stroke stays half where it crosses itself");
        check(adjusted(i, {}).px == i.px, "no adjustment changes nothing");
        Adjust a;
        a.blur = 3;
        check(adjusted(Image(20, 20, {9, 80, 200}), a).at(10, 10) == Color{9, 80, 200}, "blurring one color keeps it");
        check(hit(s, {25, 25}, 0) && !hit(s, {5, 5}, 0), "clicking on a shape");
    }
    { // vectors
        auto const f = svg::read(R"x(<?xml version="1.0"?><!-- <rect/> --><svg xmlns="x" viewBox="0 0 100 100"><defs><rect width="9" height="9"/></defs>
            <g transform="translate(10 20) scale(2)" fill="#f00"><rect x="0" y="0" width="10" height="5"/><circle cx="20" cy="10" r="4" style="fill:rgb(0,128,255);stroke:black;stroke-width:1"/></g>
            <path d="M10 80h20v-10H10zm5-2.5a5 5 0 1010 0" fill="none" stroke="#0f0" stroke-width="2"/><path d="M50 50c0-10 20-10 20 0s-20 10-20 0Z"/><polygon points="80,80 90,80 85,90"/><text>no</text></svg>)x");
        check(f.shapes.size() == 5 && f.size == Vec{100, 100}, "svg: " + std::to_string(f.shapes.size()) + " shapes");
        if (f.shapes.size() == 5) {
            auto [lo, hi] = f.shapes[0].box();
            check(distance(lo, {10, 20}) < .01f && distance(hi, {30, 30}) < .01f && f.shapes[0].fill == Color{255, 0, 0}, "svg: a rectangle in a moved group");
            check(f.shapes[1].fill == Color{0, 128, 255} && f.shapes[1].stroked && std::abs(f.shapes[1].width - 2) < .01f, "svg: style");
            check(!f.shapes[2].filled && f.shapes[2].loops.size() == 2, "svg: a path with two parts, " + std::to_string(f.shapes[2].loops.size()));
            check(std::abs(area(f.shapes[3].loops[0]) - 240) < 2, "svg: curves, area " + std::to_string(area(f.shapes[3].loops[0])));
        }
        std::string const good = R"x(<svg viewBox="0 0 10 10"><path d="M0 0L10 0 10 10zQ1 1 2 2A1 1 0 0 0 3 3" transform="rotate(20)" style="fill:#abc"/></svg>)x";
        for (int i = 0; i < 20000; i++) { std::string bad = good; for (int k = 0; k < 1 + i % 4; k++) bad[rng() % bad.size()] = static_cast<char>(32 + rng() % 95); svg::read(bad.substr(0, i % 7 ? bad.size() : rng() % bad.size())); }
    }
    { // fast enough to be used while drawing
        auto time = [](char const* name, double most, auto&& f) { auto const t = std::chrono::steady_clock::now(); f(); double const ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t).count(); std::printf("%-28s %7.1f ms\n", name, ms); check(ms < most, std::string(name) + " is too slow"); };
        auto const src = photo(960, 540);
        Document d = Document::fresh(960, 540, 1);
        d.layers[0].image = std::make_shared<Image>(src);
        std::vector<Piece> p;
        time("fewer colors, 960x540", 1500, [&] { fewer(src, 1, 64); });
        time("objects of a 960x540 photo", 1500, [&] { p = pieces(d, {4, 32}); });
        std::printf("%zu objects\n", p.size());
        time("drawing the canvas", 200, [&] { render(d); });
        time("tracing", 3000, [&] { trace(fewer(src, 2, 12), 2, .6f, 8); });
        time("blur", 800, [&] { Adjust a; a.blur = 8; adjusted(src, a); });
        Loop big;
        for (int i = 0; i < 1500; i++) big.push_back({std::cos(2 * kPi * i / 1500) * (300 + 40 * std::sin(i * .2f)), std::sin(2 * kPi * i / 1500) * (300 + 40 * std::sin(i * .2f))});
        time("triangles of 1500 points", 1500, [&] { check(std::abs(area(triangles({big})) - area(big)) < 300, "area of the big one"); });
    }
    std::printf(failed ? "%d FAILED\n" : "all good\n", failed);
    return failed != 0;
}
