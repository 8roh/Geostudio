// The colors of everything, and the settings they come from
#include "theme.hpp"

using namespace geode::prelude;

namespace look {

std::vector<Base> const& bases() {
    static std::vector<Base> const all{
        {"Plum", {35, 32, 44}, {23, 21, 30}, {13, 11, 18}, {68, 62, 86}, {57, 52, 72}, {236, 233, 245}, {154, 147, 176}, {92, 87, 110}},
        {"Midnight", {23, 29, 47}, {14, 18, 32}, {7, 10, 20}, {52, 64, 97}, {41, 51, 80}, {230, 236, 250}, {142, 154, 188}, {84, 95, 126}},
        {"Forest", {25, 37, 35}, {16, 25, 24}, {8, 14, 13}, {52, 76, 71}, {42, 62, 58}, {231, 243, 239}, {142, 168, 160}, {82, 106, 100}},
        {"Graphite", {39, 40, 43}, {26, 27, 30}, {15, 15, 17}, {74, 76, 82}, {61, 63, 68}, {238, 239, 241}, {158, 160, 167}, {96, 98, 104}},
        {"Black", {9, 9, 11}, {21, 21, 25}, {34, 34, 40}, {50, 50, 58}, {42, 42, 49}, {240, 240, 243}, {150, 150, 160}, {88, 88, 97}},
        {"Light", {247, 245, 251}, {231, 228, 239}, {255, 255, 255}, {201, 195, 216}, {216, 212, 228}, {45, 41, 59}, {110, 104, 131}, {168, 163, 185}},
    };
    return all;
}
std::vector<Accent> const& accents() {
    static std::vector<Accent> const all{
        {"Pink", {236, 78, 152}, {142, 100, 236}}, {"Red", {232, 72, 84}, {238, 126, 66}}, {"Orange", {234, 122, 40}, {232, 76, 118}}, {"Gold", {202, 144, 22}, {226, 98, 58}},
        {"Green", {38, 168, 104}, {28, 146, 168}}, {"Teal", {20, 158, 170}, {58, 112, 226}}, {"Blue", {62, 122, 242}, {128, 92, 238}}, {"Purple", {150, 92, 240}, {78, 108, 238}},
    };
    return all;
}

void load() {
    auto m = Mod::get();
    auto const name = m->getSettingValue<std::string>("look-base");
    auto base = std::find_if(bases().begin(), bases().end(), [&](auto& b) { return b.name == name; });
    if (base == bases().end()) base = bases().begin();
    kCard = base->card, kDark = base->dark, kField = base->field, kLine = base->line, kButton = base->button, kText = base->text, kFaint = base->faint, kOff = base->off;
    bool const light = base->card.r > 128;
    kStrong = light ? ccColor3B{18, 15, 28} : ccColor3B{255, 255, 255};
    kGood = light ? ccColor3B{14, 138, 76} : ccColor3B{110, 232, 160}, kWarn = light ? ccColor3B{178, 98, 0} : ccColor3B{255, 176, 84};
    kBad = light ? ccColor3B{200, 40, 96} : ccColor3B{255, 143, 190}, kYellow = light ? ccColor3B{156, 104, 0} : ccColor3B{255, 208, 80};

    kAccent = m->getSettingValue<ccColor3B>("look-accent");
    auto known = std::find_if(accents().begin(), accents().end(), [](auto& a) { return a.color == kAccent; });
    kSoft = known != accents().end() ? known->soft : beside(kAccent);
    // white words stay readable on it
    kOn = kAccent.r * .299f + kAccent.g * .587f + kAccent.b * .114f > 176 ? ccColor3B{24, 20, 34} : ccColor3B{255, 255, 255};

    glass = static_cast<float>(m->getSettingValue<double>("look-glass"));
    moves = m->getSettingValue<bool>("look-moves");
    revision++;
}

$on_mod(Loaded) {
    load();
    for (std::string key : {"look-base", "look-accent", "look-glass", "look-moves"}) SettingChangedEventV3(Mod::get(), key).listen([](std::shared_ptr<SettingV3>) { load(); }).leak();
}

} // namespace look
