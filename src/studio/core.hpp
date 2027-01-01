// The Studio without the game: layers, brushes, shapes, and turning all of it into objects. tests/core.cpp runs it on its own
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace studio {

inline constexpr float kPi = 3.14159265358979f;
inline constexpr int kMostPixels = 2048; // of one side

struct Vec {
    float x = 0, y = 0;
    Vec operator+(Vec o) const { return {x + o.x, y + o.y}; }
    Vec operator-(Vec o) const { return {x - o.x, y - o.y}; }
    Vec operator*(float f) const { return {x * f, y * f}; }
    bool operator==(Vec const&) const = default;
};
inline float cross(Vec a, Vec b) { return a.x * b.y - a.y * b.x; }
inline float dot(Vec a, Vec b) { return a.x * b.x + a.y * b.y; }
inline float length(Vec a) { return std::hypot(a.x, a.y); }
inline float distance(Vec a, Vec b) { return length(a - b); }
inline float distance(Vec p, Vec a, Vec b) { // to a line that ends
    Vec const d = b - a;
    float const l = dot(d, d);
    return distance(p, a + d * (l > 0 ? std::clamp(dot(p - a, d) / l, 0.f, 1.f) : 0.f));
}

struct Affine { // x' = a x + c y + tx, y' = b x + d y + ty
    float a = 1, b = 0, c = 0, d = 1, tx = 0, ty = 0;
    bool operator==(Affine const&) const = default;
    Vec operator()(Vec p) const { return {a * p.x + c * p.y + tx, b * p.x + d * p.y + ty}; }
    Affine operator*(Affine const& o) const { // first o, then this
        return {a * o.a + c * o.b, b * o.a + d * o.b, a * o.c + c * o.d, b * o.c + d * o.d, a * o.tx + c * o.ty + tx, b * o.tx + d * o.ty + ty};
    }
    float det() const { return a * d - b * c; }
    std::optional<Affine> inverse() const {
        float const k = det();
        if (!(std::abs(k) > 1e-12f)) return {};
        return Affine{d / k, -b / k, -c / k, a / k, (c * ty - d * tx) / k, (b * tx - a * ty) / k};
    }
    static Affine move(Vec v) { return {1, 0, 0, 1, v.x, v.y}; }
    static Affine scale(float x, float y) { return {x, 0, 0, y, 0, 0}; }
    static Affine turn(float angle) { return {std::cos(angle), std::sin(angle), -std::sin(angle), std::cos(angle), 0, 0}; }
    static Affine around(Vec at, Affine const& m) { return move(at) * m * move(at * -1); }
};

struct Color {
    uint8_t r = 0, g = 0, b = 0, a = 255;
    bool operator==(Color const&) const = default;
    uint32_t key() const { return r << 24 | g << 16 | b << 8 | a; }
};
struct Hsv { float h = 0, s = 0, v = 0; }; // 0 to 360, 0 to 1, 0 to 1
inline Hsv toHsv(Color c) {
    float const r = c.r / 255.f, g = c.g / 255.f, b = c.b / 255.f, hi = std::max({r, g, b}), lo = std::min({r, g, b}), d = hi - lo;
    float h = 0;
    if (d > 0) h = 60 * (hi == r ? std::fmod((g - b) / d + 6, 6.f) : hi == g ? (b - r) / d + 2 : (r - g) / d + 4);
    return {h, hi > 0 ? d / hi : 0, hi};
}
inline Color toColor(Hsv c, uint8_t alpha = 255) {
    auto f = [&](float n) { float const k = std::fmod(n + c.h / 60 + 6, 6.f); return static_cast<uint8_t>(std::lround(255 * std::clamp(c.v - c.v * c.s * std::clamp(std::min(k, 4 - k), 0.f, 1.f), 0.f, 1.f))); };
    return {f(5), f(3), f(1), alpha};
}
inline Color mix(Color a, Color b, float t) {
    auto f = [t](int x, int y) { return static_cast<uint8_t>(std::lround(x + (y - x) * t)); };
    return {f(a.r, b.r), f(a.g, b.g), f(a.b, b.b), f(a.a, b.a)};
}
// `c` over what is there, both not multiplied with their alpha
inline void blend(Color& on, Color c, float cover = 1) {
    float const top = c.a / 255.f * cover, under = on.a / 255.f * (1 - top), all = top + under;
    if (top <= 0) return;
    auto f = [&](int x, int y) { return static_cast<uint8_t>(std::lround((x * under + y * top) / all)); };
    on = {f(on.r, c.r), f(on.g, c.g), f(on.b, c.b), static_cast<uint8_t>(std::lround(all * 255))};
}

struct Image {
    int w = 0, h = 0;
    std::vector<Color> px;
    Image() = default;
    Image(int w, int h, Color c = {0, 0, 0, 0}) : w(w), h(h), px(static_cast<size_t>(w) * h, c) {}
    bool in(int x, int y) const { return x >= 0 && y >= 0 && x < w && y < h; }
    Color& at(int x, int y) { return px[static_cast<size_t>(y) * w + x]; }
    Color at(int x, int y) const { return px[static_cast<size_t>(y) * w + x]; }
    Color get(int x, int y) const { return in(x, y) ? at(x, y) : Color{0, 0, 0, 0}; }
    Color smooth(float x, float y) const { // between four pixels
        x -= .5f, y -= .5f;
        int const x0 = static_cast<int>(std::floor(x)), y0 = static_cast<int>(std::floor(y));
        float const fx = x - x0, fy = y - y0;
        float sum[4] = {};
        for (int i = 0; i < 4; i++) {
            Color const c = get(x0 + i % 2, y0 + i / 2);
            float const k = (i % 2 ? fx : 1 - fx) * (i / 2 ? fy : 1 - fy) * c.a;
            sum[0] += c.r * k, sum[1] += c.g * k, sum[2] += c.b * k, sum[3] += k;
        }
        if (sum[3] < .5f) return {0, 0, 0, 0};
        auto f = [&](float v) { return static_cast<uint8_t>(std::clamp(std::lround(v / sum[3]), 0l, 255l)); };
        return {f(sum[0]), f(sum[1]), f(sum[2]), static_cast<uint8_t>(std::clamp(std::lround(sum[3]), 0l, 255l))};
    }
};
struct Box { // of pixels, x1 and y1 are not in it
    int x0 = 1 << 30, y0 = 1 << 30, x1 = -(1 << 30), y1 = -(1 << 30);
    bool empty() const { return x0 >= x1 || y0 >= y1; }
    void add(Vec p, float r = 0) { x0 = std::min(x0, static_cast<int>(std::floor(p.x - r))), y0 = std::min(y0, static_cast<int>(std::floor(p.y - r))), x1 = std::max(x1, static_cast<int>(std::ceil(p.x + r))), y1 = std::max(y1, static_cast<int>(std::ceil(p.y + r))); }
    void add(Box const& o) { if (!o.empty()) x0 = std::min(x0, o.x0), y0 = std::min(y0, o.y0), x1 = std::max(x1, o.x1), y1 = std::max(y1, o.y1); }
    Box cut(int w, int h) const { return {std::max(x0, 0), std::max(y0, 0), std::min(x1, w), std::min(y1, h)}; }
};

// == shapes

using Loop = std::vector<Vec>;
using Loops = std::vector<Loop>; // holes are loops inside of others

struct Shape {
    enum Kind : uint8_t { Rect, Ellipse, Path }; // the first two are one wide and high around 0, 0
    Kind kind = Path;
    Affine at;
    Loops loops; // of a path
    bool closed = true, filled = true, stroked = false;
    Color fill, stroke;
    float width = 4; // of the stroke, in pixels of the canvas
    bool operator==(Shape const&) const = default;

    Loops outline(int round = 0) const { // where it is on the canvas
        Loops out;
        if (kind == Rect) out = {{{-.5f, -.5f}, {.5f, -.5f}, {.5f, .5f}, {-.5f, .5f}}};
        else if (kind == Ellipse) {
            if (!round) round = std::clamp(static_cast<int>(3 * std::sqrt(std::max(length({at.a, at.b}), length({at.c, at.d})))), 12, 96);
            out.emplace_back();
            for (int i = 0; i < round; i++) out[0].push_back({std::cos(2 * kPi * i / round) * .5f, std::sin(2 * kPi * i / round) * .5f});
        } else out = loops;
        for (auto& l : out) for (auto& p : l) p = at(p);
        return out;
    }
    std::pair<Vec, Vec> box() const {
        Vec lo{1e9f, 1e9f}, hi{-1e9f, -1e9f};
        for (auto& l : outline()) for (auto p : l) lo = {std::min(lo.x, p.x), std::min(lo.y, p.y)}, hi = {std::max(hi.x, p.x), std::max(hi.y, p.y)};
        return {lo, hi};
    }
    Box pixels() const { auto [lo, hi] = box(); Box b; b.add(lo, stroked ? width / 2 + 1 : 1), b.add(hi, stroked ? width / 2 + 1 : 1); return b; }
};

inline bool inside(Loops const& loops, Vec p) { // even-odd
    bool in = false;
    for (auto& l : loops) for (size_t i = 0, k = l.size() - 1; i < l.size(); k = i++)
        if ((l[i].y > p.y) != (l[k].y > p.y) && p.x < (l[k].x - l[i].x) * (p.y - l[i].y) / (l[k].y - l[i].y) + l[i].x) in = !in;
    return in;
}
inline bool hit(Shape const& s, Vec p, float reach) {
    auto const loops = s.outline();
    if (s.filled && s.closed && inside(loops, p)) return true;
    if (s.stroked) reach += s.width / 2;
    for (auto& l : loops) for (size_t i = 0; i + (s.closed ? 0 : 1) < l.size(); i++) if (distance(p, l[i], l[(i + 1) % l.size()]) <= reach) return true;
    return !loops.empty() && loops[0].size() == 1 && distance(p, loops[0][0]) <= reach;
}

// fewer points that stay within `off` of the line
inline Loop simpler(Loop const& in, float off, bool closed = false) {
    if (in.size() < 3) return in;
    std::vector<char> keep(in.size(), 0);
    std::vector<std::pair<size_t, size_t>> todo;
    size_t const last = in.size() - 1;
    keep[0] = keep[last] = 1;
    if (closed) { // the point that is the furthest away from the first one halves it
        size_t distant = 0;
        for (size_t i = 1; i < in.size(); i++) if (distance(in[i], in[0]) > distance(in[distant], in[0])) distant = i;
        keep[distant] = 1;
        todo = {{0, distant}, {distant, last}};
    } else todo = {{0, last}};
    while (!todo.empty()) {
        auto [a, b] = todo.back();
        todo.pop_back();
        size_t worst = 0;
        float most = off;
        for (size_t i = a + 1; i < b; i++) if (float const d = distance(in[i], in[a], in[b]); d > most) most = d, worst = i;
        if (worst) keep[worst] = 1, todo.push_back({a, worst}), todo.push_back({worst, b});
    }
    Loop out;
    for (size_t i = 0; i < in.size(); i++) if (keep[i]) out.push_back(in[i]);
    if (closed && out.size() > 3 && distance(out.back(), in[0], out[out.size() - 2]) <= off) out.pop_back();
    return out;
}
inline void curve(Loop& to, Vec b, Vec c, Vec d, float zoom = 1) { // from the last point of `to`. `zoom` = how much larger it gets shown
    Vec const a = to.back();
    int const n = std::clamp(static_cast<int>(1.5f * std::sqrt(zoom * (distance(a, b) + distance(b, c) + distance(c, d)))), 2, 48);
    for (int i = 1; i <= n; i++) {
        float const t = static_cast<float>(i) / n, u = 1 - t;
        to.push_back(a * (u * u * u) + b * (3 * u * u * t) + c * (3 * u * t * t) + d * (t * t * t));
    }
}
inline Shape regular(int corners, float inner) { // a polygon, or a star when `inner` is less than 1
    Shape s;
    s.loops.emplace_back();
    int const n = inner < 1 ? corners * 2 : corners;
    for (int i = 0; i < n; i++) {
        float const r = inner < 1 && i % 2 ? .5f * inner : .5f, a = 2 * kPi * i / n - kPi / 2;
        s.loops[0].push_back({std::cos(a) * r, std::sin(a) * r});
    }
    return s;
}

// == drawing into pixels

// calls `put(x, y, cover)` for every pixel that `loops` cover. even-odd, 4 lines per pixel and exact sideways
template <class F> void raster(Loops const& loops, int w, int h, F&& put) {
    Box b;
    for (auto& l : loops) for (auto p : l) b.add(p);
    b = b.cut(w, h);
    if (b.empty()) return;
    std::vector<float> row(b.x1 - b.x0), xs;
    for (int y = b.y0; y < b.y1; y++) {
        std::fill(row.begin(), row.end(), 0.f);
        bool any = false;
        for (int s = 0; s < 4; s++) {
            float const at = y + (s + .5f) / 4;
            xs.clear();
            for (auto& l : loops) for (size_t i = 0, k = l.size() - 1; i < l.size(); k = i++)
                if ((l[i].y > at) != (l[k].y > at)) xs.push_back((l[k].x - l[i].x) * (at - l[i].y) / (l[k].y - l[i].y) + l[i].x);
            std::sort(xs.begin(), xs.end());
            for (size_t i = 0; i + 1 < xs.size(); i += 2) {
                float const x0 = std::max(xs[i], static_cast<float>(b.x0)), x1 = std::min(xs[i + 1], static_cast<float>(b.x1));
                if (x1 <= x0) continue;
                any = true;
                for (int x = static_cast<int>(x0); x < b.x1 && x < x1; x++) row[x - b.x0] += .25f * (std::min<float>(x1, x + 1.f) - std::max<float>(x0, static_cast<float>(x)));
            }
        }
        if (any) for (int x = b.x0; x < b.x1; x++) if (row[x - b.x0] > .002f) put(x, y, std::min(row[x - b.x0], 1.f));
    }
}
// how much of a pixel a round line covers
inline float covered(Vec pixel, Vec a, Vec b, float width) { return std::clamp(width / 2 - distance(pixel, a, b) + .5f, 0.f, std::min(1.f, width)); }

inline void draw(Image& on, Shape const& s, float opacity = 1) {
    auto const loops = s.outline();
    if (s.filled && s.closed) raster(loops, on.w, on.h, [&](int x, int y, float c) { blend(on.at(x, y), s.fill, c * opacity); });
    if (!s.stroked || s.width <= 0) return;
    Box const all = s.pixels().cut(on.w, on.h);
    if (all.empty()) return;
    int const w = all.x1 - all.x0;
    std::vector<float> cover(static_cast<size_t>(w) * (all.y1 - all.y0));
    for (auto& l : loops) for (size_t i = 0; i < l.size(); i++) {
        if (i + 1 == l.size() && !s.closed && l.size() > 1) break;
        Vec const a = l[i], b = l[(i + 1) % l.size()];
        Box seg;
        seg.add(a, s.width / 2 + 1), seg.add(b, s.width / 2 + 1);
        seg = seg.cut(on.w, on.h);
        for (int y = seg.y0; y < seg.y1; y++) for (int x = seg.x0; x < seg.x1; x++) {
            auto& c = cover[static_cast<size_t>(y - all.y0) * w + x - all.x0];
            c = std::max(c, covered({x + .5f, y + .5f}, a, b, s.width));
        }
    }
    for (int y = all.y0; y < all.y1; y++) for (int x = all.x0; x < all.x1; x++) if (float const c = cover[static_cast<size_t>(y - all.y0) * w + x - all.x0]; c > 0) blend(on.at(x, y), s.stroke, c * opacity);
}

// == layers

struct Layer {
    std::string name;
    bool visible = true, locked = false, glow = false; // glow is what the game calls blending
    float opacity = 1;
    bool vector = false;
    std::shared_ptr<Image const> image; // of a pixel layer, any size
    Affine place;                       // where that is on the canvas
    std::vector<Shape> shapes;          // of a shape layer
};

struct Document {
    int w = 480, h = 270;
    float unit = 1; // of the level, for one pixel
    std::vector<Layer> layers; // the last one is on top
    int active = 0;
    Layer* layer() { return active >= 0 && active < static_cast<int>(layers.size()) ? &layers[active] : nullptr; }
    static Document fresh(int w, int h, float unit) {
        Document d;
        d.w = w, d.h = h, d.unit = unit;
        d.add("Layer 1", false);
        return d;
    }
    Layer& add(std::string name, bool vector) {
        Layer l;
        l.name = std::move(name), l.vector = vector;
        if (!vector) l.image = std::make_shared<Image>(w, h);
        int const at = layers.empty() ? 0 : std::clamp(active + 1, 0, static_cast<int>(layers.size()));
        layers.insert(layers.begin() + at, std::move(l));
        active = at;
        return layers[at];
    }
};
inline bool flat(Layer const& l, Document const& d) { return l.image && l.image->w == d.w && l.image->h == d.h && l.place == Affine{}; } // its pixels are those of the canvas

// what a layer looks like on the canvas
inline void draw(Image& on, Layer const& l, Box area, float opacity) {
    area = area.cut(on.w, on.h);
    if (area.empty()) return;
    if (l.vector) {
        for (auto& s : l.shapes) {
            Box const b = s.pixels();
            if (b.x0 < area.x1 && b.x1 > area.x0 && b.y0 < area.y1 && b.y1 > area.y0) draw(on, s, opacity);
        }
        return;
    }
    if (!l.image) return;
    if (l.place == Affine{}) {
        for (int y = area.y0; y < std::min(area.y1, l.image->h); y++) for (int x = area.x0; x < std::min(area.x1, l.image->w); x++) if (Color const c = l.image->at(x, y); c.a) blend(on.at(x, y), c, opacity);
        return;
    }
    auto const back = l.place.inverse();
    if (!back) return;
    // a picture that gets much smaller takes the middle of several
    int const n = std::clamp(static_cast<int>(std::lround(std::max(length({back->a, back->b}), length({back->c, back->d})))), 1, 8);
    for (int y = area.y0; y < area.y1; y++) for (int x = area.x0; x < area.x1; x++) {
        float sum[4] = {};
        for (int i = 0; i < n * n; i++) {
            Vec const p = (*back)({x + (i % n + .5f) / n, y + (i / n + .5f) / n});
            if (p.x < 0 || p.y < 0 || p.x >= l.image->w || p.y >= l.image->h) continue;
            Color const c = n > 1 ? l.image->at(static_cast<int>(p.x), static_cast<int>(p.y)) : l.image->smooth(p.x, p.y);
            sum[0] += c.r * c.a, sum[1] += c.g * c.a, sum[2] += c.b * c.a, sum[3] += c.a;
        }
        if (sum[3] <= 0) continue;
        auto f = [&](float v) { return static_cast<uint8_t>(std::clamp(std::lround(v / sum[3]), 0l, 255l)); };
        blend(on.at(x, y), {f(sum[0]), f(sum[1]), f(sum[2]), static_cast<uint8_t>(std::lround(sum[3] / (n * n)))}, opacity);
    }
}
inline Image render(Document const& d) {
    Image out(d.w, d.h);
    for (auto& l : d.layers) if (l.visible) draw(out, l, {0, 0, d.w, d.h}, l.opacity);
    return out;
}
// keeps what every layer looks like, so that only what changed gets drawn again
class Canvas {
public:
    Image shown;
    void forget(int layer = -1) { if (layer < 0) m_flats.clear(); else if (layer < static_cast<int>(m_flats.size())) m_flats[layer].reset(); }
    Image const& look(Document const& d, int i) {
        auto& l = d.layers[i];
        if (!l.vector && flat(l, d)) return *l.image;
        m_flats.resize(std::max(m_flats.size(), d.layers.size()));
        if (!m_flats[i]) {
            auto on = std::make_shared<Image>(d.w, d.h);
            draw(*on, l, {0, 0, d.w, d.h}, 1);
            m_flats[i] = on;
        }
        return *m_flats[i];
    }
    Box compose(Document const& d, Box area) {
        if (shown.w != d.w || shown.h != d.h) shown = Image(d.w, d.h), area = {0, 0, d.w, d.h};
        area = area.cut(d.w, d.h);
        for (int y = area.y0; y < area.y1; y++) for (int x = area.x0; x < area.x1; x++) shown.at(x, y) = {0, 0, 0, 0};
        for (int i = 0; i < static_cast<int>(d.layers.size()); i++) if (auto& l = d.layers[i]; l.visible && l.opacity > 0) {
            auto& from = look(d, i);
            for (int y = area.y0; y < area.y1; y++) for (int x = area.x0; x < area.x1; x++) if (Color const c = from.at(x, y); c.a) {
                Color& on = shown.at(x, y);
                if (!l.glow || !on.a) { blend(on, c, l.opacity); continue; }
                float const k = c.a / 255.f * l.opacity; // light gets added
                auto add = [k](int a, int b) { return static_cast<uint8_t>(std::min(255.f, a + b * k)); };
                on = {add(on.r, c.r), add(on.g, c.g), add(on.b, c.b), std::max(on.a, static_cast<uint8_t>(c.a * l.opacity))};
            }
        }
        return area;
    }
private:
    std::vector<std::shared_ptr<Image const>> m_flats;
};
inline Box content(Image const& i) { // what is not see-through
    Box b;
    for (int y = 0; y < i.h; y++) for (int x = 0; x < i.w; x++) if (i.at(x, y).a) b.x0 = std::min(b.x0, x), b.y0 = std::min(b.y0, y), b.x1 = std::max(b.x1, x + 1), b.y1 = std::max(b.y1, y + 1);
    return b;
}
inline void move(Layer& l, Affine const& m) { if (l.vector) for (auto& s : l.shapes) s.at = m * s.at; else l.place = m * l.place; }
// the canvas becomes that part of it
inline void crop(Document& d, Box b) {
    for (auto& l : d.layers) move(l, Affine::move({static_cast<float>(-b.x0), static_cast<float>(-b.y0)}));
    d.w = b.x1 - b.x0, d.h = b.y1 - b.y0;
}

// the pixels of the layer as those of the canvas, to paint on them
inline Image& paintable(Document& d, Layer& l) {
    if (!flat(l, d)) {
        auto on = std::make_shared<Image>(d.w, d.h);
        draw(*on, l, {0, 0, d.w, d.h}, 1);
        l.image = on, l.place = {}, l.vector = false, l.shapes.clear();
    } else l.image = std::make_shared<Image>(*l.image); // the history keeps the old one
    return const_cast<Image&>(*l.image);
}

// == tools

struct Brush { float size = 12, hardness = 1, opacity = 1; Color color; bool erase = false, mirror = false; };
// one stroke. it never gets darker where it crosses itself
class Stroke {
public:
    Stroke(Image& on, Brush brush) : m_on(on), m_before(on), m_brush(brush), m_cover(on.px.size()) {}
    Box to(Vec p) { // what changed
        Vec const from = m_last.value_or(p);
        m_last = p;
        Box b = line(from, p);
        float const w = static_cast<float>(m_on.w);
        if (m_brush.mirror) b.add(line({w - from.x, from.y}, {w - p.x, p.y}));
        return b;
    }
private:
    Box line(Vec from, Vec p) {
        float const r = m_brush.size / 2;
        Box b;
        b.add(from, r + 1), b.add(p, r + 1);
        b = b.cut(m_on.w, m_on.h);
        for (int y = b.y0; y < b.y1; y++) for (int x = b.x0; x < b.x1; x++) {
            float const d = distance({x + .5f, y + .5f}, from, p), soft = std::max(.5f, r * (1 - m_brush.hardness));
            float const c = std::clamp((r + .5f - d) / (soft + .5f), 0.f, 1.f);
            size_t const i = static_cast<size_t>(y) * m_on.w + x;
            if (c <= m_cover[i]) continue;
            m_cover[i] = c;
            Color now = m_before.px[i];
            if (m_brush.erase) now.a = static_cast<uint8_t>(std::lround(now.a * (1 - c * m_brush.opacity)));
            else blend(now, m_brush.color, c * m_brush.opacity);
            m_on.px[i] = now;
        }
        return b;
    }
    Image& m_on;
    Image m_before;
    Brush m_brush;
    std::vector<float> m_cover;
    std::optional<Vec> m_last;
};

inline bool alike(Color a, Color b, int off) {
    if (a.a < 8 && b.a < 8) return true;
    return std::abs(a.r - b.r) <= off && std::abs(a.g - b.g) <= off && std::abs(a.b - b.b) <= off && std::abs(a.a - b.a) <= off;
}
// everything around it with nearly the same color. `with` = nothing makes it see-through
inline int fill(Image& on, int x, int y, std::optional<Color> with, int off) {
    if (!on.in(x, y)) return 0;
    Color const from = on.at(x, y);
    std::vector<char> done(on.px.size());
    std::vector<int> todo{y * on.w + x};
    done[todo[0]] = 1;
    int n = 0;
    while (!todo.empty()) {
        int const i = todo.back(), px = i % on.w, py = i / on.w;
        todo.pop_back(), n++;
        if (with) on.px[i] = *with; else on.px[i] = {0, 0, 0, 0};
        for (auto [dx, dy] : {std::pair{1, 0}, {-1, 0}, {0, 1}, {0, -1}}) if (on.in(px + dx, py + dy)) {
            int const k = i + dx + dy * on.w;
            if (!done[k] && alike(on.px[k], from, off)) done[k] = 1, todo.push_back(k);
        }
    }
    return n;
}
inline void gradient(Image& on, Vec a, Vec b, Color from, Color to, bool round) {
    float const l = std::max(distance(a, b), .001f);
    for (int y = 0; y < on.h; y++) for (int x = 0; x < on.w; x++) {
        Vec const p{x + .5f, y + .5f};
        on.at(x, y) = mix(from, to, std::clamp(round ? distance(p, a) / l : dot(p - a, b - a) / (l * l), 0.f, 1.f));
    }
}

struct Adjust { // all at 0 changes nothing
    float brightness = 0, contrast = 0, saturation = 0, hue = 0; // -1 to 1, hue in degrees
    int blur = 0, levels = 0; // in pixels, and how many steps every color has
    bool invert = false, gray = false;
};
inline Image adjusted(Image in, Adjust const& a) {
    if (a.blur > 0) for (int pass = 0; pass < 2; pass++) for (bool down : {false, true}) { // two times a box is close to a round one
        Image const src = in;
        int const n = down ? in.h : in.w, lines = down ? in.w : in.h;
        for (int k = 0; k < lines; k++) {
            float s[4] = {};
            auto add = [&](int i, float by) { if (i >= 0 && i < n) { Color const c = down ? src.at(k, i) : src.at(i, k); s[0] += by * c.r * c.a, s[1] += by * c.g * c.a, s[2] += by * c.b * c.a, s[3] += by * c.a; } };
            for (int i = 0; i < a.blur; i++) add(i, 1);
            for (int i = 0; i < n; i++) {
                add(i + a.blur, 1), add(i - a.blur - 1, -1);
                auto f = [&](float v) { return static_cast<uint8_t>(s[3] > .5f ? std::clamp(v / s[3] + .5f, 0.f, 255.f) : 0.f); };
                (down ? in.at(k, i) : in.at(i, k)) = {f(s[0]), f(s[1]), f(s[2]), static_cast<uint8_t>(std::clamp(s[3] / (2 * a.blur + 1) + .5f, 0.f, 255.f))};
            }
        }
    }
    for (auto& c : in.px) if (c.a) {
        auto f = [&](uint8_t& v) {
            float x = v / 255.f;
            if (a.invert) x = 1 - x;
            x = (x - .5f) * (a.contrast >= 0 ? 1 + a.contrast * 3 : 1 + a.contrast) + .5f + a.brightness;
            v = static_cast<uint8_t>(std::lround(std::clamp(x, 0.f, 1.f) * 255));
        };
        f(c.r), f(c.g), f(c.b);
        if (a.gray) c.r = c.g = c.b = static_cast<uint8_t>(std::lround(c.r * .299f + c.g * .587f + c.b * .114f));
        if (a.saturation != 0 || a.hue != 0) {
            Hsv h = toHsv(c);
            h.s = std::clamp(h.s * (1 + a.saturation), 0.f, 1.f), h.h = std::fmod(h.h + a.hue + 720, 360.f);
            c = toColor(h, c.a);
        }
        if (a.levels > 1) for (auto v : {&c.r, &c.g, &c.b}) *v = static_cast<uint8_t>(std::lround(std::lround(*v / 255.f * (a.levels - 1)) * 255.f / (a.levels - 1)));
    }
    return in;
}

// == fewer colors

struct Indexed { // 0 = nothing there
    int w = 0, h = 0;
    std::vector<uint16_t> px;
    std::vector<Color> colors; // of 1, 2, 3...
};
// `cell` pixels become one, with at most `colors` different ones. see-through ones snap to quarters
inline Indexed fewer(Image const& in, int cell, int colors) {
    Indexed out;
    out.w = (in.w + cell - 1) / cell, out.h = (in.h + cell - 1) / cell;
    std::vector<Color> cells(static_cast<size_t>(out.w) * out.h);
    for (int y = 0; y < out.h; y++) for (int x = 0; x < out.w; x++) {
        float s[4] = {};
        int n = 0;
        for (int py = y * cell; py < std::min((y + 1) * cell, in.h); py++) for (int px = x * cell; px < std::min((x + 1) * cell, in.w); px++, n++) {
            Color const c = in.at(px, py);
            s[0] += c.r * c.a, s[1] += c.g * c.a, s[2] += c.b * c.a, s[3] += c.a;
        }
        int const alpha = static_cast<int>(std::lround(s[3] / n / 255 * 4));
        auto f = [&](float v) { return static_cast<uint8_t>(std::lround(v / s[3])); };
        cells[static_cast<size_t>(y) * out.w + x] = alpha ? Color{f(s[0]), f(s[1]), f(s[2]), static_cast<uint8_t>(alpha * 255 / 4)} : Color{0, 0, 0, 0};
    }
    // the same ones together
    std::unordered_map<uint32_t, int> count;
    for (auto c : cells) if (c.a) count[c.key()]++;
    if (count.size() > 4096) { // a photo. steps of 4 are not visible and make this a lot faster
        count.clear();
        for (auto& c : cells) if (c.a) { for (auto v : {&c.r, &c.g, &c.b}) *v = static_cast<uint8_t>((*v & 0xFC) | 2); count[c.key()]++; }
    }
    struct Entry { Color c; int n; };
    std::vector<Entry> all;
    for (auto [k, n] : count) all.push_back({{static_cast<uint8_t>(k >> 24), static_cast<uint8_t>(k >> 16), static_cast<uint8_t>(k >> 8), static_cast<uint8_t>(k)}, n});
    std::sort(all.begin(), all.end(), [](auto& a, auto& b) { return a.n != b.n ? a.n > b.n : a.c.key() < b.c.key(); });
    colors = std::clamp(colors, 1, 4096);
    if (static_cast<int>(all.size()) > colors) { // median cut: the box with the most to win gets halved
        struct Cut { size_t from, to; double worth; int along; };
        auto channel = [](Color c, int i) { return i == 0 ? c.r : i == 1 ? c.g : i == 2 ? c.b : c.a; };
        auto rate = [&](size_t from, size_t to) {
            Cut cut{from, to, 0, 0};
            for (int i = 0; i < 4; i++) {
                double n = 0, sum = 0, square = 0;
                for (size_t k = from; k < to; k++) { double const v = channel(all[k].c, i); n += all[k].n, sum += v * all[k].n, square += v * v * all[k].n; }
                double const spread = (square - sum * sum / n) * (i == 3 ? 4 : 1);
                if (spread > cut.worth) cut.worth = spread, cut.along = i;
            }
            return cut;
        };
        std::vector<Cut> boxes{rate(0, all.size())};
        while (static_cast<int>(boxes.size()) < colors) {
            auto best = std::max_element(boxes.begin(), boxes.end(), [](auto& a, auto& b) { return a.worth < b.worth; });
            if (best->worth <= 0) break;
            Cut const c = *best;
            std::sort(all.begin() + c.from, all.begin() + c.to, [&](auto& a, auto& b) { int const x = channel(a.c, c.along), y = channel(b.c, c.along); return x != y ? x < y : a.c.key() < b.c.key(); });
            double sum = 0, n = 0;
            for (size_t k = c.from; k < c.to; k++) sum += static_cast<double>(channel(all[k].c, c.along)) * all[k].n, n += all[k].n;
            size_t at = c.from + 1; // where it passes the middle
            while (at + 1 < c.to && channel(all[at].c, c.along) <= sum / n) at++;
            *best = rate(c.from, at);
            boxes.push_back(rate(at, c.to));
        }
        std::vector<Entry> palette;
        for (auto& b : boxes) {
            double s[4] = {}, n = 0;
            for (size_t k = b.from; k < b.to; k++) { for (int i = 0; i < 4; i++) s[i] += static_cast<double>(channel(all[k].c, i)) * all[k].n; n += all[k].n; }
            Color c{static_cast<uint8_t>(std::lround(s[0] / n)), static_cast<uint8_t>(std::lround(s[1] / n)), static_cast<uint8_t>(std::lround(s[2] / n)), static_cast<uint8_t>(std::clamp(std::lround(s[3] / n / 255 * 4), 1l, 4l) * 255 / 4)};
            palette.push_back({c, static_cast<int>(n)});
        }
        all = std::move(palette);
    }
    std::unordered_map<uint32_t, uint16_t> nearest;
    for (auto& e : all) out.colors.push_back(e.c);
    out.px.resize(cells.size());
    for (size_t i = 0; i < cells.size(); i++) if (Color const c = cells[i]; c.a) {
        auto [it, fresh] = nearest.try_emplace(c.key(), 0);
        if (fresh) {
            int best = 1 << 30;
            for (size_t k = 0; k < out.colors.size(); k++) {
                Color const o = out.colors[k];
                int const r = c.r - o.r, g = c.g - o.g, b = c.b - o.b, a = c.a - o.a;
                if (int const d = 3 * r * r + 6 * g * g + 2 * b * b + 8 * a * a; d < best) best = d, it->second = static_cast<uint16_t>(k + 1);
            }
        }
        out.px[i] = it->second;
    }
    // the most used one first, unused ones go
    std::vector<int> used(out.colors.size() + 1);
    for (auto p : out.px) used[p]++;
    std::vector<uint16_t> order, now(out.colors.size() + 1);
    for (size_t k = 1; k < used.size(); k++) if (used[k]) order.push_back(static_cast<uint16_t>(k));
    std::sort(order.begin(), order.end(), [&](auto a, auto b) { return used[a] != used[b] ? used[a] > used[b] : a < b; });
    std::vector<Color> sorted;
    for (auto k : order) sorted.push_back(out.colors[k - 1]), now[k] = static_cast<uint16_t>(sorted.size());
    out.colors = std::move(sorted);
    for (auto& p : out.px) p = now[p];
    return out;
}

struct Tile { int x, y, w, h; uint16_t color; };
// as few rectangles as it finds. later ones lie on top of earlier ones, so an earlier one may run below them
inline std::vector<Tile> tiles(Indexed const& in) {
    std::vector<Tile> out;
    bool const solid = std::all_of(in.colors.begin(), in.colors.end(), [](Color c) { return c.a == 255; });
    std::vector<char> done(in.px.size());
    std::vector<std::vector<int>> cells(in.colors.size() + 1);
    for (size_t i = 0; i < in.px.size(); i++) cells[in.px[i]].push_back(static_cast<int>(i));
    for (size_t c = 1; c < cells.size(); c++) {
        auto free = [&](int i) { return in.px[i] == c || (solid && in.px[i] > c); };
        auto needs = [&](int i) { return in.px[i] == c && !done[i]; };
        for (int i : cells[c]) if (!done[i]) {
            int const x0 = i % in.w, y0 = i / in.w;
            // grows to the right and down, whatever covers more that is still open
            Tile best{x0, y0, 1, 1, static_cast<uint16_t>(c)};
            int most = 0, sum = 0, wide = in.w - x0;
            std::vector<int> column(wide);
            for (int y = y0; y < in.h && wide > 0; y++) {
                int w = 0;
                while (w < wide && free(y * in.w + x0 + w)) w++;
                wide = w;
                sum = 0;
                for (int x = 0; x < wide; x++) { column[x] += needs(y * in.w + x0 + x); sum += column[x]; if (sum > most) most = sum, best.w = x + 1, best.h = y - y0 + 1; }
            }
            for (int y = best.y; y < best.y + best.h; y++) for (int x = best.x; x < best.x + best.w; x++) if (in.px[y * in.w + x] == c) done[y * in.w + x] = 1;
            out.push_back(best);
        }
    }
    return out;
}

// the edges of every color as shapes. each one also covers what lies on top of it, so there are no cracks
inline std::vector<Shape> trace(Indexed const& in, float cell, float smooth, int least) {
    std::vector<Shape> out;
    int const w = in.w + 1;
    for (size_t c = 1; c <= in.colors.size(); c++) {
        auto on = [&](int x, int y) { return x >= 0 && y >= 0 && x < in.w && y < in.h && in.px[y * in.w + x] >= c; };
        auto own = [&](int x, int y) { return x >= 0 && y >= 0 && x < in.w && y < in.h && in.px[y * in.w + x] == c; };
        // from corner to corner with the inside on the right. bit 0 to 3 = leaves to the right, down, left, up
        std::vector<uint8_t> edges(static_cast<size_t>(w) * (in.h + 1));
        for (int y = 0; y <= in.h; y++) for (int x = 0; x <= in.w; x++) {
            if (on(x, y) && !on(x, y - 1)) edges[y * w + x] |= 1;
            if (on(x - 1, y) && !on(x, y)) edges[y * w + x] |= 2;
            if (on(x - 1, y - 1) && !on(x - 1, y)) edges[y * w + x] |= 4;
            if (on(x, y - 1) && !on(x - 1, y - 1)) edges[y * w + x] |= 8;
        }
        static constexpr int dx[] = {1, 0, -1, 0}, dy[] = {0, 1, 0, -1};
        struct Ring { Loop points; float area; bool own; };
        std::vector<Ring> rings;
        for (int start = 0; start < static_cast<int>(edges.size()); start++) while (edges[start]) {
            int at = start, dir = 0;
            while (!(edges[at] >> dir & 1)) dir++;
            Ring ring{{}, 0, false};
            do {
                edges[at] &= static_cast<uint8_t>(~(1 << dir));
                int const x = at % w, y = at / w;
                ring.points.push_back({static_cast<float>(x), static_cast<float>(y)});
                int const rx = dir == 0 ? x : dir == 1 ? x - 1 : dir == 2 ? x - 1 : x, ry = dir == 0 ? y : dir == 1 ? y : dir == 2 ? y - 1 : y - 1;
                ring.own |= own(rx, ry);
                at += dx[dir] + dy[dir] * w;
                if (at == start) break;
                int const turn = (dir + 1) % 4; // to the right first, so corners that only touch stay apart
                int next = turn;
                for (int k : {turn, dir, (dir + 3) % 4}) if (edges[at] >> k & 1) { next = k; break; }
                dir = next;
            } while (edges[at]);
            for (size_t i = 0, k = ring.points.size() - 1; i < ring.points.size(); k = i++) ring.area += cross(ring.points[k], ring.points[i]) / 2;
            rings.push_back(std::move(ring));
        }
        // a hole belongs to the smallest ring around it
        std::vector<int> outer;
        for (size_t i = 0; i < rings.size(); i++) if (rings[i].area > 0) outer.push_back(static_cast<int>(i));
        std::sort(outer.begin(), outer.end(), [&](int a, int b) { return rings[a].area < rings[b].area; });
        std::map<int, Shape> shapes;
        auto finish = [&](Loop const& ring) {
            Loop middle; // through the middle of the edges, that rounds the stairs off
            for (size_t i = 0; i < ring.size(); i++) middle.push_back((ring[i] + ring[(i + 1) % ring.size()]) * .5f);
            Loop l = simpler(smooth > 0 ? middle : ring, smooth > 0 ? smooth : .01f, true);
            for (auto& p : l) p = p * cell;
            return l;
        };
        for (int i : outer) if (rings[i].area >= least) {
            Shape s;
            s.fill = in.colors[c - 1];
            s.loops.push_back(finish(rings[i].points));
            if (s.loops[0].size() >= 3) shapes[i] = std::move(s);
        }
        for (auto& r : rings) if (r.area < 0 && -r.area >= least) for (int i : outer) {
            if (rings[i].area < -r.area || !inside({rings[i].points}, r.points[0] + Vec{r.points[1] - r.points[0]} * .5f + Vec{(r.points[1] - r.points[0]).y, -(r.points[1] - r.points[0]).x} * -.5f)) continue;
            if (auto it = shapes.find(i); it != shapes.end()) if (auto l = finish(r.points); l.size() >= 3) it->second.loops.push_back(std::move(l));
            break;
        }
        for (auto& [i, s] : shapes) out.push_back(std::move(s));
    }
    return out;
}

// == triangles

// of a polygon with holes, by cutting off ears
inline std::vector<std::array<Vec, 3>> triangles(Loops loops) {
    std::vector<std::array<Vec, 3>> out;
    auto area = [](Loop const& l) { float a = 0; for (size_t i = 0, k = l.size() - 1; i < l.size(); k = i++) a += cross(l[k], l[i]); return a / 2; };
    for (auto& l : loops) { // no points twice
        Loop n;
        for (auto p : l) if (n.empty() || distance(n.back(), p) > 1e-4f) n.push_back(p);
        while (n.size() > 1 && distance(n.front(), n.back()) <= 1e-4f) n.pop_back();
        l = std::move(n);
    }
    std::erase_if(loops, [&](Loop const& l) { return l.size() < 3 || std::abs(area(l)) < 1e-5f; });
    std::sort(loops.begin(), loops.end(), [&](auto& a, auto& b) { return std::abs(area(a)) > std::abs(area(b)); });
    struct Part { Loop outer; Loops holes; };
    std::vector<Part> parts;
    std::vector<int> depth(loops.size());
    std::vector<int> part(loops.size(), -1);
    for (size_t i = 0; i < loops.size(); i++) {
        int within = -1;
        for (size_t k = 0; k < i; k++) if (inside({loops[k]}, loops[i][0]) || inside({loops[k]}, (loops[i][0] + loops[i][1]) * .5f)) depth[i]++, within = static_cast<int>(k);
        if (depth[i] % 2 == 0) {
            if (area(loops[i]) < 0) std::reverse(loops[i].begin(), loops[i].end());
            part[i] = static_cast<int>(parts.size());
            parts.push_back({loops[i], {}});
        } else if (within >= 0 && part[within] >= 0) {
            if (area(loops[i]) > 0) std::reverse(loops[i].begin(), loops[i].end());
            parts[part[within]].holes.push_back(loops[i]);
        }
    }
    auto in = [](Vec p, Vec a, Vec b, Vec c) { return cross(b - a, p - a) >= 0 && cross(c - b, p - b) >= 0 && cross(a - c, p - c) >= 0; };
    for (auto& [outer, holes] : parts) {
        // each hole gets connected with a cut to the right
        std::sort(holes.begin(), holes.end(), [](auto& a, auto& b) { auto x = [](Loop const& l) { return std::max_element(l.begin(), l.end(), [](Vec a, Vec b) { return a.x < b.x; })->x; }; return x(a) > x(b); });
        for (auto& hole : holes) {
            size_t const from = std::max_element(hole.begin(), hole.end(), [](Vec a, Vec b) { return a.x < b.x; }) - hole.begin();
            Vec const m = hole[from];
            float x = 1e30f;
            size_t to = outer.size();
            Vec at;
            for (size_t i = 0; i < outer.size(); i++) {
                Vec const a = outer[i], b = outer[(i + 1) % outer.size()];
                if ((a.y > m.y) == (b.y > m.y)) continue;
                float const cx = a.x + (b.x - a.x) * (m.y - a.y) / (b.y - a.y);
                if (cx >= m.x - 1e-4f && cx < x) x = cx, at = {cx, m.y}, to = a.x > b.x ? i : (i + 1) % outer.size();
            }
            if (to == outer.size()) continue;
            // unless something is in the way, then to that
            Vec const p = outer[to];
            float best = 1e30f;
            size_t see = to;
            for (size_t i = 0; i < outer.size(); i++) if (i != to && outer[i].x >= m.x && (in(outer[i], m, at, p) || in(outer[i], m, p, at))) {
                Vec const before = outer[(i + outer.size() - 1) % outer.size()], after = outer[(i + 1) % outer.size()];
                if (cross(outer[i] - before, after - outer[i]) > 0) continue; // only corners that point in
                float const slope = std::abs(outer[i].y - m.y) / std::max(outer[i].x - m.x, 1e-6f);
                if (slope < best) best = slope, see = i;
            }
            Loop joined(outer.begin(), outer.begin() + see + 1);
            for (size_t i = 0; i <= hole.size(); i++) joined.push_back(hole[(from + i) % hole.size()]);
            joined.insert(joined.end(), outer.begin() + see, outer.end());
            outer = std::move(joined);
        }
        std::vector<int> left(outer.size());
        for (size_t i = 0; i < left.size(); i++) left[i] = static_cast<int>(i);
        size_t at = 0, tried = 0;
        while (left.size() > 2) {
            size_t const n = left.size();
            if (tried > n) { at = 0; } // not a clean polygon. takes the best corner that turns the right way instead of giving up
            Vec const a = outer[left[(at + n - 1) % n]], b = outer[left[at % n]], c = outer[left[(at + 1) % n]];
            float const turn = cross(b - a, c - b);
            bool ear = turn > 1e-7f;
            if (tried > n) {
                float most = 0;
                size_t which = 0;
                for (size_t i = 0; i < n; i++) if (float const t = cross(outer[left[i]] - outer[left[(i + n - 1) % n]], outer[left[(i + 1) % n]] - outer[left[i]]); t > most) most = t, which = i;
                if (most <= 1e-7f) break;
                out.push_back({outer[left[(which + n - 1) % n]], outer[left[which]], outer[left[(which + 1) % n]]});
                left.erase(left.begin() + which);
                tried = 0, at = 0;
                continue;
            }
            if (std::abs(turn) <= 1e-7f) { left.erase(left.begin() + at % n); at = at % n ? at % n - 1 : 0; tried = 0; continue; } // on a line
            if (ear) for (size_t i = 0; i < n && ear; i++) if (Vec const p = outer[left[i]]; p != a && p != b && p != c && in(p, a, b, c)) ear = false;
            if (!ear) { at = (at + 1) % n, tried++; continue; }
            out.push_back({a, b, c});
            left.erase(left.begin() + at % n);
            at = at % n % left.size(), tried = 0;
        }
    }
    return out;
}

// == objects

struct Piece {
    enum Kind : uint8_t { Square, Triangle, Circle } kind; // one wide and high around 0, 0. the triangle has its right corner at -.5, -.5
    Affine at;
    Color color;
    int order = 0; // higher ones are in front
    bool glow = false;
};
struct Quality { int cell = 4, colors = 32; }; // of pixel layers

inline Piece line(Vec a, Vec b, float width) {
    Vec const d = b - a;
    float const l = std::max(length(d), 1e-4f);
    return {Piece::Square, {d.x, d.y, -d.y / l * width, d.x / l * width, (a.x + b.x) / 2, (a.y + b.y) / 2}, {}};
}
inline Piece triangle(std::array<Vec, 3> const& t) { // any triangle is that one, just skewed
    Vec const x = t[1] - t[0], y = t[2] - t[0], middle = t[0] + (x + y) * .5f;
    return {Piece::Triangle, {x.x, x.y, y.x, y.y, middle.x, middle.y}, {}};
}
inline Color faded(Color c, float opacity) { c.a = static_cast<uint8_t>(std::lround(std::clamp(std::lround(c.a / 255.f * opacity * 20), 0l, 20l) * 255 / 20.f)); return c; } // in steps of 5%, each takes a color channel

inline std::vector<Piece> pieces(Shape const& s, float opacity) {
    std::vector<Piece> out;
    auto const loops = s.outline(24);
    if (Color const c = faded(s.fill, opacity); s.filled && s.closed && c.a) {
        if (s.kind != Shape::Path) out.push_back({s.kind == Shape::Rect ? Piece::Square : Piece::Circle, s.at, c});
        else {
            auto t = triangles(loops);
            std::vector<char> used(t.size());
            for (size_t i = 0; i < t.size(); i++) if (!used[i]) {
                Piece p = triangle(t[i]);
                // two that make a parallelogram are one square
                for (size_t k = i + 1; k < std::min(t.size(), i + 24) && !used[i]; k++) if (!used[k]) for (int a = 0; a < 3 && !used[i]; a++) for (int b = 0; b < 3; b++) {
                    Vec const p0 = t[i][a], p1 = t[i][(a + 1) % 3], p2 = t[i][(a + 2) % 3], across = t[k][b];
                    if (distance(p1, t[k][(b + 2) % 3]) > .01f || distance(p2, t[k][(b + 1) % 3]) > .01f || distance(p1 + p2 - p0, across) > .05f) continue;
                    Vec const x = p1 - p0, y = p2 - p0, m = (p1 + p2) * .5f;
                    p = {Piece::Square, {x.x, x.y, y.x, y.y, m.x, m.y}, {}};
                    used[i] = used[k] = 1;
                    break;
                }
                p.color = c;
                out.push_back(p);
            }
        }
    }
    if (Color const c = faded(s.stroke, opacity); s.stroked && s.width > 0 && c.a) for (auto l : loops) {
        if (s.kind == Shape::Path) l = simpler(l, .15f, s.closed && l.size() > 3);
        size_t const n = l.size(), segments = s.closed ? n : n - 1;
        for (size_t i = 0; i < segments && n > 1; i++) { Piece p = line(l[i], l[(i + 1) % n], s.width); p.color = c, p.order = 1; out.push_back(p); }
        for (size_t i = 0; i < n; i++) if (s.width > 1) { // corners that hardly turn need no round one
            if (n > 2 && (s.closed || (i && i + 1 < n))) {
                Vec const a = l[i] - l[(i + n - 1) % n], b = l[(i + 1) % n] - l[i];
                if (dot(a, b) > 0 && std::abs(cross(a, b)) / (length(a) * length(b) + 1e-9f) * s.width / 2 < .25f) continue;
            }
            out.push_back({Piece::Circle, {s.width, 0, 0, s.width, l[i].x, l[i].y}, c, 1});
        }
    }
    return out;
}
inline std::vector<Piece> pieces(Document const& d, Quality const& q) {
    std::vector<Piece> out;
    int order = 0;
    for (auto& l : d.layers) {
        if (!l.visible) continue;
        size_t const from = out.size();
        int top = order;
        if (l.vector) for (auto& s : l.shapes) {
            auto add = pieces(s, l.opacity);
            for (auto& p : add) p.order += order, top = std::max(top, p.order), out.push_back(p);
            if (!add.empty()) order = top + 1;
        } else {
            Image on(d.w, d.h);
            draw(on, l, {0, 0, d.w, d.h}, 1);
            auto const in = fewer(on, q.cell, q.colors);
            bool const over = std::all_of(in.colors.begin(), in.colors.end(), [](Color c) { return c.a == 255; });
            float const cell = static_cast<float>(q.cell);
            for (auto& t : tiles(in)) {
                // the last ones may stick out of the canvas
                float const w = std::min((t.x + t.w) * cell, static_cast<float>(d.w)) - t.x * cell, h = std::min((t.y + t.h) * cell, static_cast<float>(d.h)) - t.y * cell;
                Color const c = faded(in.colors[t.color - 1], l.opacity);
                if (!c.a) continue;
                out.push_back({Piece::Square, {w, 0, 0, h, t.x * cell + w / 2, t.y * cell + h / 2}, c, order + (over ? t.color - 1 : 0)});
                top = std::max(top, out.back().order);
            }
            order = top + 1;
        }
        for (size_t i = from; i < out.size(); i++) out[i].glow = l.glow;
    }
    return out;
}

// how the game writes it down. y goes up there and rotations go the other way around
struct Transform { float x, y, scaleX, scaleY, rotationX, rotationY; };
inline Transform transform(Affine const& m, float size) { // `size` = that of the sprite
    float const deg = 180 / kPi;
    // the sideways axis is m(1, 0), the upwards one is -m(0, 1) seen with y down
    return {m.tx, -m.ty, length({m.a, m.b}) / size, length({m.c, m.d}) / size, std::atan2(-m.c, m.d) * deg, std::atan2(m.b, m.a) * deg};
}

// == vectors from a file

namespace svg {
inline std::string lower(std::string s) { for (auto& c : s) if (c >= 'A' && c <= 'Z') c += 32; return s; }
class Numbers {
public:
    explicit Numbers(std::string_view s) : m_s(s) {}
    void skip() { while (m_at < m_s.size() && (std::strchr(" \t\r\n,", m_s[m_at]))) m_at++; }
    bool more() { skip(); return m_at < m_s.size() && (std::strchr("+-.0123456789", m_s[m_at])); }
    char letter() { skip(); return m_at < m_s.size() ? m_s[m_at++] : 0; }
    bool end() { skip(); return m_at >= m_s.size(); }
    float next() {
        skip();
        size_t e = m_at;
        bool point = false, exp = false;
        if (e < m_s.size() && (m_s[e] == '-' || m_s[e] == '+')) e++;
        for (; e < m_s.size(); e++) {
            char const c = m_s[e];
            if (c >= '0' && c <= '9') continue;
            if (c == '.' && !point && !exp) { point = true; continue; }
            if ((c == 'e' || c == 'E') && !exp && e + 1 < m_s.size() && std::strchr("+-0123456789", m_s[e + 1])) { exp = true; e++; continue; }
            break;
        }
        if (e == m_at) { m_at = std::min(m_at + 1, m_s.size()); return 0; }
        float const v = std::strtof(std::string(m_s.substr(m_at, e - m_at)).c_str(), nullptr);
        m_at = e;
        return std::isfinite(v) ? std::clamp(v, -1e6f, 1e6f) : 0;
    }
    float flag() { skip(); return m_at < m_s.size() ? static_cast<float>(m_s[m_at++] == '1') : 0; } // 0 and 1 may stick together
private:
    std::string_view m_s;
    size_t m_at = 0;
};
inline void arc(Loop& to, Vec r, float turn, bool large, bool sweep, Vec end, float zoom) {
    Vec const a = to.back();
    r = {std::abs(r.x), std::abs(r.y)};
    if (r.x < 1e-5f || r.y < 1e-5f || a == end) { to.push_back(end); return; }
    float const c = std::cos(turn), s = std::sin(turn);
    Vec const half = (a - end) * .5f, p{c * half.x + s * half.y, -s * half.x + c * half.y};
    float const big = p.x * p.x / (r.x * r.x) + p.y * p.y / (r.y * r.y);
    if (big > 1) r = r * std::sqrt(big);
    float const under = r.x * r.x * p.y * p.y + r.y * r.y * p.x * p.x;
    float const k = (large == sweep ? -1 : 1) * std::sqrt(std::max(0.f, (r.x * r.x * r.y * r.y - under) / under));
    Vec const m{k * r.x * p.y / r.y, -k * r.y * p.x / r.x}, middle = Vec{c * m.x - s * m.y, s * m.x + c * m.y} + (a + end) * .5f;
    float const from = std::atan2((p.y - m.y) / r.y, (p.x - m.x) / r.x);
    float by = std::atan2((-p.y - m.y) / r.y, (-p.x - m.x) / r.x) - from;
    if (sweep && by < 0) by += 2 * kPi;
    if (!sweep && by > 0) by -= 2 * kPi;
    int const n = std::clamp(static_cast<int>(std::abs(by) * 1.5f * std::sqrt(zoom * std::max(r.x, r.y))), 4, 96);
    for (int i = 1; i <= n; i++) { float const t = from + by * i / n; to.push_back(i == n ? end : Vec{middle.x + c * r.x * std::cos(t) - s * r.y * std::sin(t), middle.y + s * r.x * std::cos(t) + c * r.y * std::sin(t)}); }
}
inline Loops path(std::string_view d, bool& closed, float zoom = 1) {
    Loops out;
    Numbers in(d);
    char cmd = 0, before = 0;
    Vec at, start, handle;
    closed = false;
    auto open = [&] { if (out.empty() || out.back().empty()) { if (out.empty()) out.emplace_back(); out.back().push_back(at); } };
    size_t steps = 0;
    while (!in.end() && steps++ < 200000) {
        if (!in.more()) cmd = in.letter(); else if (!cmd) break;
        bool const rel = cmd >= 'a';
        char const c = rel ? cmd - 32 : cmd;
        Vec const o = rel ? at : Vec{};
        auto point = [&] { float const x = in.next(), y = in.next(); return Vec{x, y} + o; };
        auto bend = [&](Vec b, Vec cc, Vec e) { open(); curve(out.back(), b, cc, e, zoom); at = e; };
        switch (c) {
            case 'M': at = start = point(); if (!out.empty() && out.back().size() < 2) out.pop_back(); out.push_back({at}); cmd = rel ? 'l' : 'L'; break;
            case 'L': open(); out.back().push_back(at = point()); break;
            case 'H': open(); at.x = in.next() + o.x; out.back().push_back(at); break;
            case 'V': open(); at.y = in.next() + o.y; out.back().push_back(at); break;
            case 'C': { Vec const b = point(), h = point(), e = point(); bend(b, h, e); handle = h; break; }
            case 'S': { Vec const b = std::strchr("CS", before) && before ? at * 2 - handle : at, h = point(), e = point(); bend(b, h, e); handle = h; break; }
            case 'Q': case 'T': {
                Vec const h = c == 'Q' ? point() : std::strchr("QT", before) && before ? at * 2 - handle : at, e = point(), a = at;
                bend(a + (h - a) * (2 / 3.f), e + (h - e) * (2 / 3.f), e);
                handle = h;
                break;
            }
            case 'A': { float const rx = in.next(), ry = in.next(), turn = in.next() * kPi / 180; bool const large = in.flag(), sweep = in.flag(); Vec const e = point(); open(); arc(out.back(), {rx, ry}, turn, large, sweep, e, zoom); at = e; break; }
            case 'Z': closed = true; at = start; if (!out.empty()) out.emplace_back(); cmd = 0; break;
            default: return out;
        }
        before = c;
        size_t points = 0;
        for (auto& l : out) points += l.size();
        if (points > 200000) break;
    }
    std::erase_if(out, [](Loop const& l) { return l.size() < 2; });
    return out;
}
inline std::optional<Color> color(std::string s) {
    s = lower(s);
    std::erase(s, ' ');
    if (s.empty() || s == "none" || s == "transparent" || s.starts_with("url(")) return {};
    if (s[0] == '#') {
        auto hex = [](char c) { return c >= 'a' ? c - 'a' + 10 : c - '0'; };
        if (s.find_first_not_of("0123456789abcdef", 1) != s.npos) return Color{};
        if (s.size() == 4 || s.size() == 5) return Color{static_cast<uint8_t>(hex(s[1]) * 17), static_cast<uint8_t>(hex(s[2]) * 17), static_cast<uint8_t>(hex(s[3]) * 17)};
        if (s.size() >= 7) return Color{static_cast<uint8_t>(hex(s[1]) * 16 + hex(s[2])), static_cast<uint8_t>(hex(s[3]) * 16 + hex(s[4])), static_cast<uint8_t>(hex(s[5]) * 16 + hex(s[6]))};
        return Color{};
    }
    if (s.starts_with("rgb")) {
        Numbers n(std::string_view(s).substr(s.find('(') == s.npos ? s.size() : s.find('(') + 1));
        bool const percent = s.find('%') != s.npos;
        float v[3];
        for (auto& x : v) { x = n.next() * (percent ? 2.55f : 1); if (percent) n.letter(); }
        auto f = [](float x) { return static_cast<uint8_t>(std::clamp(x, 0.f, 255.f)); };
        return Color{f(v[0]), f(v[1]), f(v[2])};
    }
    static std::map<std::string, Color> const names{{"black", {0, 0, 0}}, {"white", {255, 255, 255}}, {"red", {255, 0, 0}}, {"green", {0, 128, 0}}, {"lime", {0, 255, 0}}, {"blue", {0, 0, 255}}, {"yellow", {255, 255, 0}}, {"cyan", {0, 255, 255}}, {"aqua", {0, 255, 255}}, {"magenta", {255, 0, 255}}, {"fuchsia", {255, 0, 255}}, {"gray", {128, 128, 128}}, {"grey", {128, 128, 128}}, {"silver", {192, 192, 192}}, {"orange", {255, 165, 0}}, {"purple", {128, 0, 128}}, {"pink", {255, 192, 203}}, {"brown", {165, 42, 42}}, {"navy", {0, 0, 128}}, {"teal", {0, 128, 128}}, {"maroon", {128, 0, 0}}, {"olive", {128, 128, 0}}, {"gold", {255, 215, 0}}, {"crimson", {220, 20, 60}}, {"tomato", {255, 99, 71}}, {"skyblue", {135, 206, 235}}, {"violet", {238, 130, 238}}, {"indigo", {75, 0, 130}}, {"darkgray", {169, 169, 169}}, {"lightgray", {211, 211, 211}}};
    auto it = names.find(s);
    return it == names.end() ? Color{} : it->second;
}
inline Affine moved(std::string_view s) {
    Affine out;
    while (true) {
        size_t const open = s.find('('), close = s.find(')');
        if (open == s.npos || close == s.npos || close < open) return out;
        std::string name = lower(std::string(s.substr(0, open)));
        std::erase_if(name, [](char c) { return c < 'a' || c > 'z'; });
        Numbers n(s.substr(open + 1, close - open - 1));
        std::vector<float> v;
        while (n.more() && v.size() < 6) v.push_back(n.next());
        size_t const given = v.size();
        v.resize(6);
        if (name == "translate") out = out * Affine::move({v[0], v[1]});
        else if (name == "scale") out = out * Affine::scale(v[0], given > 1 ? v[1] : v[0]);
        else if (name == "rotate") out = out * Affine::around({v[1], v[2]}, Affine::turn(v[0] * kPi / 180));
        else if (name == "matrix" && given == 6) out = out * Affine{v[0], v[1], v[2], v[3], v[4], v[5]};
        else if (name == "skewx") out = out * Affine{1, 0, std::tan(v[0] * kPi / 180), 1, 0, 0};
        else if (name == "skewy") out = out * Affine{1, std::tan(v[0] * kPi / 180), 0, 1, 0, 0};
        s = s.substr(close + 1);
    }
}
struct Style { std::optional<Color> fill = Color{}, stroke; float width = 1, opacity = 1, fillOpacity = 1, strokeOpacity = 1; Affine at; bool hidden = false; };
struct File { std::vector<Shape> shapes; Vec from, size; };

inline File read(std::string_view s) {
    File out;
    std::vector<Style> stack{{}};
    std::vector<std::string> names;
    size_t at = 0;
    bool first = true;
    while ((at = s.find('<', at)) != s.npos && out.shapes.size() < 20000) {
        if (s.substr(at, 4) == "<!--") { at = s.find("-->", at); if (at == s.npos) break; continue; }
        // the end of the tag, a > in quotes doesn't count
        size_t end = at + 1;
        for (char quote = 0; end < s.size(); end++) { if (quote) { if (s[end] == quote) quote = 0; } else if (s[end] == '"' || s[end] == '\'') quote = s[end]; else if (s[end] == '>') break; }
        if (end >= s.size()) break;
        std::string_view tag = s.substr(at + 1, end - at - 1);
        at = end + 1;
        if (tag.empty() || tag[0] == '?' || tag[0] == '!') continue;
        if (tag[0] == '/') { if (names.size() && stack.size() > 1) names.pop_back(), stack.pop_back(); continue; }
        bool const alone = tag.back() == '/';
        if (alone) tag.remove_suffix(1);
        size_t p = 0;
        while (p < tag.size() && !std::strchr(" \t\r\n", tag[p])) p++;
        std::string name = lower(std::string(tag.substr(0, p)));
        if (auto colon = name.find(':'); colon != name.npos) name = name.substr(colon + 1);
        std::map<std::string, std::string> a;
        while (p < tag.size()) {
            while (p < tag.size() && std::strchr(" \t\r\n", tag[p])) p++;
            size_t const eq = tag.find('=', p);
            if (eq == tag.npos) break;
            std::string key(tag.substr(p, eq - p));
            while (!key.empty() && std::strchr(" \t\r\n", key.back())) key.pop_back();
            size_t open = eq + 1;
            while (open < tag.size() && std::strchr(" \t\r\n", tag[open])) open++;
            if (open >= tag.size() || (tag[open] != '"' && tag[open] != '\'')) break;
            size_t const close = tag.find(tag[open], open + 1);
            if (close == tag.npos) break;
            a[key] = std::string(tag.substr(open + 1, close - open - 1));
            p = close + 1;
        }
        if (auto it = a.find("style"); it != a.end()) { // the same things, written in one
            std::string_view st = it->second;
            std::map<std::string, std::string> more;
            while (!st.empty()) {
                size_t const semi = st.find(';'), colon = st.find(':');
                if (colon != st.npos && colon < semi) { std::string k(st.substr(0, colon)); std::erase_if(k, [](char c) { return std::strchr(" \t\r\n", c); }); more[k] = std::string(st.substr(colon + 1, semi == st.npos ? st.npos : semi - colon - 1)); }
                if (semi == st.npos) break;
                st = st.substr(semi + 1);
            }
            for (auto& [k, v] : more) a[k] = v;
        }
        auto num = [&](char const* k, float other = 0) { auto it = a.find(k); return it == a.end() ? other : Numbers(it->second).next(); };
        Style st = stack.back();
        if (a.contains("fill")) st.fill = color(a["fill"]);
        if (a.contains("stroke")) st.stroke = color(a["stroke"]);
        if (a.contains("transform")) st.at = st.at * moved(a["transform"]);
        st.width = num("stroke-width", st.width), st.opacity *= num("opacity", 1), st.fillOpacity = num("fill-opacity", st.fillOpacity), st.strokeOpacity = num("stroke-opacity", st.strokeOpacity);
        static constexpr std::string_view never[] = {"defs", "clippath", "mask", "symbol", "pattern", "marker", "lineargradient", "radialgradient", "filter", "style", "script", "metadata", "title", "desc", "text"};
        st.hidden |= std::find(std::begin(never), std::end(never), name) != std::end(never) || (a.contains("display") && a["display"].find("none") != std::string::npos);
        if (name == "svg" && first) {
            first = false;
            if (a.contains("viewBox")) { Numbers n(a["viewBox"]); out.from.x = n.next(), out.from.y = n.next(), out.size.x = n.next(), out.size.y = n.next(); }
            else out.size = {num("width"), num("height")};
        }
        Shape sh;
        bool ok = true;
        if (name == "rect" && (num("rx") > 0 || num("ry") > 0)) { // round corners. one of the two counts for both
            float const x = num("x"), y = num("y"), w = num("width"), h = num("height"), rx = std::min(num("rx") > 0 ? num("rx") : num("ry"), w / 2), ry = std::min(num("ry") > 0 ? num("ry") : num("rx"), h / 2);
            auto n = [](float v) { return std::to_string(v) + " "; };
            std::string const r = "A" + n(rx) + n(ry) + "0 0 1 ";
            name = "path", a["d"] = "M" + n(x + rx) + n(y) + "H" + n(x + w - rx) + r + n(x + w) + n(y + ry) + "V" + n(y + h - ry) + r + n(x + w - rx) + n(y + h) + "H" + n(x + rx) + r + n(x) + n(y + h - ry) + "V" + n(y + ry) + r + n(x + rx) + n(y) + "Z";
        }
        if (name == "path") sh.loops = path(a["d"], sh.closed, out.size.x > 0 && out.size.y > 0 ? std::clamp(400 / std::max(out.size.x, out.size.y), 1.f, 100.f) : 1), ok = !sh.loops.empty();
        else if (name == "rect") sh.kind = Shape::Rect, sh.at = Affine{num("width"), 0, 0, num("height"), num("x") + num("width") / 2, num("y") + num("height") / 2};
        else if (name == "circle") sh.kind = Shape::Ellipse, sh.at = Affine{2 * num("r"), 0, 0, 2 * num("r"), num("cx"), num("cy")};
        else if (name == "ellipse") sh.kind = Shape::Ellipse, sh.at = Affine{2 * num("rx"), 0, 0, 2 * num("ry"), num("cx"), num("cy")};
        else if (name == "line") sh.loops = {{{num("x1"), num("y1")}, {num("x2"), num("y2")}}}, sh.closed = false;
        else if (name == "polygon" || name == "polyline") {
            Numbers n(a["points"]);
            sh.loops.emplace_back();
            while (n.more() && sh.loops[0].size() < 100000) { float const x = n.next(), y = n.next(); sh.loops[0].push_back({x, y}); }
            sh.closed = name == "polygon", ok = sh.loops[0].size() > 1;
        } else ok = false;
        if (ok && !st.hidden) {
            sh.at = st.at * sh.at;
            sh.filled = st.fill.has_value(), sh.stroked = st.stroke.has_value();
            if (st.fill) sh.fill = *st.fill, sh.fill.a = static_cast<uint8_t>(255 * std::clamp(st.opacity * st.fillOpacity, 0.f, 1.f));
            if (st.stroke) sh.stroke = *st.stroke, sh.stroke.a = static_cast<uint8_t>(255 * std::clamp(st.opacity * st.strokeOpacity, 0.f, 1.f));
            sh.width = st.width * std::sqrt(std::abs(st.at.det()));
            if (sh.filled && !sh.closed) { // an open path still gets filled, just not its last line
                if (sh.stroked) { Shape line = sh; line.filled = false, sh.stroked = false, sh.closed = true; out.shapes.push_back(sh); sh = line; } else sh.closed = true;
            }
            if ((sh.filled || sh.stroked) && (sh.kind == Shape::Path || std::abs(sh.at.det()) > 1e-9f)) out.shapes.push_back(std::move(sh));
        }
        if (!alone) names.push_back(name), stack.push_back(st);
        if (stack.size() > 512) break;
    }
    if (out.size.x <= 0 || out.size.y <= 0) {
        Vec lo{1e9f, 1e9f}, hi{-1e9f, -1e9f};
        for (auto& sh : out.shapes) { auto [l, h] = sh.box(); lo = {std::min(lo.x, l.x), std::min(lo.y, l.y)}, hi = {std::max(hi.x, h.x), std::max(hi.y, h.y)}; }
        out.from = lo, out.size = hi - lo;
    }
    return out;
}
} // namespace svg

// == saving

namespace file {
struct Writer {
    std::string out;
    template <class T> void put(T v) { out.append(reinterpret_cast<char const*>(&v), sizeof(T)); }
    void text(std::string const& s) { put<uint32_t>(static_cast<uint32_t>(s.size())); out += s; }
};
struct Reader {
    std::string_view in;
    bool ok = true;
    template <class T> T get() { T v{}; if (in.size() < sizeof(T)) { ok = false; return v; } std::memcpy(&v, in.data(), sizeof(T)); in.remove_prefix(sizeof(T)); return v; }
    float number() { float const v = get<float>(); return std::isfinite(v) ? v : (ok = false, 0.f); }
    std::string text() { auto const n = get<uint32_t>(); if (!ok || n > in.size()) { ok = false; return {}; } std::string s(in.substr(0, n)); in.remove_prefix(n); return s; }
    // a count of things that each take at least `each` bytes, so a broken file can not ask for all the memory
    uint32_t count(size_t each) { auto const n = get<uint32_t>(); if (!ok || n > in.size() / each) { ok = false; return 0; } return n; }
};
inline constexpr uint32_t kMagic = 0x31534747; // GGS1

inline std::string write(Document const& d) {
    Writer w;
    w.put(kMagic), w.put(d.w), w.put(d.h), w.put(d.unit), w.put(d.active);
    w.put<uint32_t>(static_cast<uint32_t>(d.layers.size()));
    for (auto& l : d.layers) {
        w.text(l.name);
        w.put<uint8_t>(l.visible | l.locked << 1 | l.glow << 2 | l.vector << 3);
        w.put(l.opacity), w.put(l.place);
        w.put<int>(l.image ? l.image->w : 0), w.put<int>(l.image ? l.image->h : 0);
        if (l.image) for (size_t i = 0; i < l.image->px.size();) { // the same color many times in a row is just one
            size_t n = 1;
            while (n < 65535 && i + n < l.image->px.size() && l.image->px[i + n] == l.image->px[i]) n++;
            w.put<uint16_t>(static_cast<uint16_t>(n)), w.put(l.image->px[i].key());
            i += n;
        }
        w.put<uint32_t>(static_cast<uint32_t>(l.shapes.size()));
        for (auto& s : l.shapes) {
            w.put<uint8_t>(s.kind), w.put<uint8_t>(s.closed | s.filled << 1 | s.stroked << 2);
            w.put(s.at), w.put(s.fill.key()), w.put(s.stroke.key()), w.put(s.width);
            w.put<uint32_t>(static_cast<uint32_t>(s.loops.size()));
            for (auto& p : s.loops) { w.put<uint32_t>(static_cast<uint32_t>(p.size())); for (auto v : p) w.put(v); }
        }
    }
    return std::move(w.out);
}
inline std::optional<Document> read(std::string_view in) {
    Reader r{in};
    if (r.get<uint32_t>() != kMagic) return {};
    auto side = [](int v) { return v > 0 && v <= kMostPixels; };
    auto color = [&] { auto const k = r.get<uint32_t>(); return Color{static_cast<uint8_t>(k >> 24), static_cast<uint8_t>(k >> 16), static_cast<uint8_t>(k >> 8), static_cast<uint8_t>(k)}; };
    auto affine = [&] { Affine a; for (float* v : {&a.a, &a.b, &a.c, &a.d, &a.tx, &a.ty}) *v = r.number(); return a; };
    Document d;
    d.w = r.get<int>(), d.h = r.get<int>(), d.unit = r.number(), d.active = r.get<int>();
    if (!r.ok || !side(d.w) || !side(d.h) || !(d.unit > 0 && d.unit <= 1000)) return {};
    for (auto n = r.count(40); n--;) {
        Layer l;
        l.name = r.text();
        auto const flags = r.get<uint8_t>();
        l.visible = flags & 1, l.locked = flags & 2, l.glow = flags & 4, l.vector = flags & 8;
        l.opacity = std::clamp(r.number(), 0.f, 1.f), l.place = affine();
        int const w = r.get<int>(), h = r.get<int>();
        if (!r.ok || w < 0 || h < 0 || ((w || h) && (!side(w) || !side(h)))) return {};
        if (w) {
            auto image = std::make_shared<Image>(w, h);
            for (size_t i = 0; i < image->px.size();) {
                size_t const run = r.get<uint16_t>();
                Color const c = color();
                if (!r.ok || !run || run > image->px.size() - i) return {};
                std::fill_n(image->px.begin() + i, run, c);
                i += run;
            }
            l.image = image;
        }
        for (auto k = r.count(50); k--;) {
            Shape s;
            auto const kind = r.get<uint8_t>(), is = r.get<uint8_t>();
            if (kind > Shape::Path) return {};
            s.kind = static_cast<Shape::Kind>(kind), s.closed = is & 1, s.filled = is & 2, s.stroked = is & 4;
            s.at = affine(), s.fill = color(), s.stroke = color(), s.width = r.number();
            for (auto m = r.count(4); m--;) { s.loops.emplace_back(); for (auto v = r.count(8); v--;) { float const x = r.number(), y = r.number(); s.loops.back().push_back({x, y}); } }
            if (!r.ok) return {};
            l.shapes.push_back(std::move(s));
        }
        if (!r.ok || (!l.vector && !l.image)) return {};
        d.layers.push_back(std::move(l));
    }
    if (!r.ok || d.layers.empty()) return {};
    d.active = std::clamp(d.active, 0, static_cast<int>(d.layers.size()) - 1);
    return d;
}
} // namespace file

} // namespace studio
