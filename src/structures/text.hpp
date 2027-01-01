// Objects as the text that the game copies them as: "1,8,2,300,3,195;1,1,..." Nothing of the game in here, so that it can be tested alone
#pragma once
#include <algorithm>
#include <charconv>
#include <cmath>
#include <string>
#include <string_view>
#include <vector>

namespace structures {

using Object = std::vector<std::pair<std::string, std::string>>; // in the order they were in

inline std::vector<std::string_view> split(std::string_view s, char at) {
    std::vector<std::string_view> all;
    while (!s.empty()) {
        auto const end = std::min(s.find(at), s.size());
        all.push_back(s.substr(0, end)), s.remove_prefix(std::min(end + 1, s.size()));
    }
    return all;
}
inline double number(std::string_view s, double otherwise = 0) {
    double v = 0;
    return std::from_chars(s.data(), s.data() + s.size(), v).ec == std::errc{} && std::isfinite(v) ? v : otherwise;
}
inline std::string written(double v) {
    char out[64];
    v = std::round(v * 10000) / 10000;
    auto const end = std::to_chars(out, out + sizeof out, v == 0 ? 0 : v, std::chars_format::fixed).ptr;
    return {out, end};
}
inline std::string const* get(Object const& o, std::string_view key) { for (auto& [k, v] : o) if (k == key) return &v; return nullptr; }
inline void set(Object& o, std::string_view key, std::string v) {
    for (auto& [k, was] : o) if (k == key) { was = std::move(v); return; }
    o.emplace_back(std::string(key), std::move(v));
}
// only what really is an object: a clipboard can hold anything
inline std::vector<Object> read(std::string_view text) {
    std::vector<Object> all;
    for (auto part : split(text, ';')) {
        auto const words = split(part, ',');
        if (words.size() < 6 || words[0] != "1" || number(words[1]) < 1) continue;
        Object o;
        for (size_t i = 0; i + 1 < words.size(); i += 2) o.emplace_back(std::string(words[i]), std::string(words[i + 1]));
        if (get(o, "2") && get(o, "3")) all.push_back(std::move(o));
    }
    return all;
}
inline std::string write(std::vector<Object> const& all) {
    std::string s;
    for (auto& o : all) {
        for (size_t i = 0; i < o.size(); i++) s += (i ? "," : "") + o[i].first + "," + o[i].second;
        s += ";";
    }
    return s;
}
struct Box { double x0 = 1e18, y0 = 1e18, x1 = -1e18, y1 = -1e18; double x() const { return (x0 + x1) / 2; } double y() const { return (y0 + y1) / 2; } };
inline Box box(std::vector<Object> const& all) { // of the middles of the objects
    Box b;
    for (auto& o : all) {
        double const x = number(*get(o, "2")), y = number(*get(o, "3"));
        b.x0 = std::min(b.x0, x), b.x1 = std::max(b.x1, x), b.y0 = std::min(b.y0, y), b.y1 = std::max(b.y1, y);
    }
    return b;
}

inline std::vector<Object> moved(std::vector<Object> all, double x, double y) {
    for (auto& o : all) set(o, "2", written(number(*get(o, "2")) + x)), set(o, "3", written(number(*get(o, "3")) + y));
    return all;
}
// like the buttons of the game do it, around the middle
inline std::vector<Object> flipped(std::vector<Object> all, bool up) {
    auto const b = box(all);
    for (auto& o : all) {
        auto const at = up ? "3" : "2", flip = up ? "5" : "4";
        set(o, at, written(2 * (up ? b.y() : b.x()) - number(*get(o, at))));
        auto const f = get(o, flip);
        set(o, flip, f && *f == "1" ? "0" : "1");
        for (auto key : {"6", "131", "132"}) if (auto r = get(o, key)) set(o, key, written(-number(*r)));
    }
    return all;
}

// each copy is this much further than the one before it. turns clockwise, like the game
struct Step { double x = 30, y = 0, turn = 0, scale = 1; };
inline std::vector<Object> repeat(std::vector<Object> const& from, int times, Step const& by) {
    std::vector<Object> all;
    if (from.empty()) return all;
    auto const b = box(from);
    double links = 0;
    for (auto& o : from) if (auto l = get(o, "108")) links = std::max(links, number(*l));
    for (int i = 1; i <= times; i++) {
        double const a = by.turn * i, r = a * 3.14159265358979323846 / 180, s = std::pow(by.scale, i);
        for (auto o : from) {
            double const x = number(*get(o, "2")) - b.x(), y = number(*get(o, "3")) - b.y();
            set(o, "2", written(b.x() + by.x * i + (x * std::cos(r) + y * std::sin(r)) * s));
            set(o, "3", written(b.y() + by.y * i + (y * std::cos(r) - x * std::sin(r)) * s));
            if (by.turn != 0) {
                if (get(o, "131") || get(o, "132")) { for (auto key : {"131", "132"}) { auto v = get(o, key); set(o, key, written(std::fmod((v ? number(*v) : 0) + a, 360))); } }
                else { auto v = get(o, "6"); set(o, "6", written(std::fmod((v ? number(*v) : 0) + a, 360))); }
            }
            if (by.scale != 1) {
                if (get(o, "128") || get(o, "129")) for (auto key : {"128", "129"}) { auto v = get(o, key); set(o, key, written((v ? number(*v, 1) : 1) * s)); }
                else { auto v = get(o, "32"); set(o, "32", written((v ? number(*v, 1) : 1) * s)); }
            }
            if (auto l = get(o, "108")) set(o, "108", written(number(*l) + links * i)); // what is linked stays linked, but only with its own copy
            all.push_back(std::move(o));
        }
    }
    return all;
}
inline std::vector<Object> turned(std::vector<Object> const& all, double by) { return repeat(all, 1, {0, 0, by, 1}); }

} // namespace structures
