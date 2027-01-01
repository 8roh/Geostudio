// Turns what the Studio drew into objects of the level
#pragma once
#include "core.hpp"
#include <Geode/binding/LevelEditorLayer.hpp>

namespace studio {
struct PlaceOptions {
    Quality quality;
    int zLayer = 5; // T1
    bool group = true, highDetail = false;
};
struct Placed {
    geode::Ref<cocos2d::CCArray> objects;
    int channels = 0, group = 0;
};
int channelsOf(std::vector<Piece> const& pieces);
// `corner` is where the upper left one of the canvas is in the level, `unit` the size of a pixel there
Placed place(LevelEditorLayer* editor, std::vector<Piece> const& pieces, cocos2d::CCPoint corner, float unit, PlaceOptions const& options);
}
