// clang++ -std=c++23 tests/structures.cpp && a.exe
#include "../src/structures/text.hpp"
#include <cstdio>
using namespace structures;
static int failed = 0;
#define CHECK(x) do { if (!(x)) failed++, std::printf("FAIL line %d: %s\n", __LINE__, #x); } while (0)
static double at(Object const& o, char const* key) { auto v = get(o, key); return v ? number(*v) : -999; }

int main() {
    std::string const two = "1,1,2,300,3,195,6,90;1,8,2,360,3,195,108,4;";
    auto const all = read(two);
    CHECK(all.size() == 2 && write(all) == two);
    CHECK(box(all).x() == 330 && box(all).y() == 195);
    // anything can be in a clipboard
    for (auto junk : {"", ";", ";;;", "hello", "https://a.b/c?1,2,3;", "1,2", "1,,2,,3,;", "1,0,2,5,3,5;", "1,1,2;", ",,,,,,,"}) CHECK(read(junk).empty());
    CHECK(read("kS38,1_255;1,1,2,0,3,0;").size() == 1);
    CHECK(at(read("1,1,2,nan,3,1e999;")[0], "2") == 0);

    auto r = repeat(all, 3, {30, 15, 0, 1});
    CHECK(r.size() == 6 && at(r[0], "2") == 330 && at(r[0], "3") == 210 && at(r[5], "2") == 450 && at(r[5], "3") == 240 && at(r[0], "6") == 90);
    CHECK(at(r[1], "108") == 8 && at(r[5], "108") == 16);
    // a quarter to the right: what was left is above now
    r = repeat(all, 1, {0, 0, 90, 1});
    CHECK(at(r[0], "2") == 330 && at(r[0], "3") == 225 && at(r[0], "6") == 180 && at(r[1], "3") == 165 && at(r[1], "6") == 90);
    r = repeat(all, 2, {0, 0, 0, .5});
    CHECK(at(r[0], "2") == 315 && at(r[0], "32") == .5 && at(r[2], "32") == .25 && at(r[2], "2") == 322.5);
    r = repeat(read("1,1,2,0,3,0,128,2,129,3;"), 1, {0, 0, 0, 2});
    CHECK(at(r[0], "128") == 4 && at(r[0], "129") == 6 && at(r[0], "32") == -999);
    r = flipped(all, false);
    CHECK(at(r[0], "2") == 360 && at(r[1], "2") == 300 && at(r[0], "4") == 1 && at(r[0], "6") == -90);
    CHECK(write(flipped(read("1,1,2,0,3,10,5,1;"), true)) == "1,1,2,0,3,10,5,0;");
    CHECK(at(moved(all, -300, 5)[0], "2") == 0 && at(moved(all, -300, 5)[0], "3") == 200);
    CHECK(repeat({}, 5, {}).empty());
    CHECK(written(-0.00001) == "0" && written(1234567.5) == "1234567.5");
    std::puts(failed ? "FAILED" : "all good");
    return failed;
}
