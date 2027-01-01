#include "place.hpp"
#include <Geode/Geode.hpp>
#include <Geode/binding/ColorAction.hpp>
#include <Geode/binding/GJEffectManager.hpp>
#include <Geode/binding/LevelSettingsObject.hpp>
#include <Geode/binding/UndoObject.hpp>
#include <set>

using namespace geode::prelude;

namespace studio {

// like Piece::Kind. All of them are white and in the same sprite sheet, or one could never lie between two others
struct Part { int id; float size; Affine turn; };
static constexpr int kSquare = 211, kTriangle = 693, kCircle = 3637;
static Part const kParts[] = {{kSquare, 30, {}}, {kTriangle, 30, {-1, 0, 0, -1, 0, 0}}, {kCircle, 50, {}}};

using Channel = std::pair<uint8_t, bool>; // how see-through, and if it glows
static std::set<Channel> channels(std::vector<Piece> const& pieces) {
    std::set<Channel> out;
    for (auto& p : pieces) out.insert({p.color.a, p.glow});
    return out;
}
int channelsOf(std::vector<Piece> const& pieces) { return static_cast<int>(channels(pieces).size()); }

// All of them are pure red, every object turns that into its own color with its HSV. So a picture takes one channel and not hundreds
static std::map<Channel, int> prepare(LevelEditorLayer* editor, std::vector<Piece> const& pieces) {
    std::set<int> used;
    for (auto o : CCArrayExt<GameObject*>(editor->m_objects)) for (auto c : {o->m_baseColor, o->m_detailColor}) if (c) used.insert(c->m_colorID), used.insert(c->m_defaultColorID);
    auto effects = editor->m_levelSettings->m_effectManager;
    std::map<Channel, int> out;
    int next = 1;
    for (auto& c : channels(pieces)) {
        auto taken = [&](int id) { return used.contains(id) || (id < static_cast<int>(effects->m_colorActionVector.size()) && effects->m_colorActionVector[id]); };
        while (next < 1000 && taken(next)) next++;
        if (next >= 1000) return {};
        auto action = effects->getColorAction(next);
        action->m_color = action->m_fromColor = action->m_toColor = {255, 0, 0};
        action->m_currentOpacity = action->m_fromOpacity = action->m_toOpacity = c.first / 255.f;
        action->m_blending = c.second;
        out[c] = next++;
    }
    return out;
}

Placed place(LevelEditorLayer* editor, std::vector<Piece> const& pieces, CCPoint corner, float unit, PlaceOptions const& options) {
    Placed out{CCArray::create()};
    auto const ids = prepare(editor, pieces);
    if (ids.empty()) return out;
    if (options.group) out.group = editor->getNextFreeGroupID({});
    std::string s;
    s.reserve(pieces.size() * 130);
    for (auto& p : pieces) {
        auto const& part = kParts[p.kind];
        auto const t = transform(Affine::scale(unit, unit) * p.at * part.turn, part.size);
        auto const c = toHsv(p.color);
        fmt::format_to(std::back_inserter(s), "1,{},2,{:.3f},3,{:.3f},128,{:.4f},129,{:.4f}", part.id, corner.x + t.x, corner.y + t.y - 90 /* strings count from the ground */, t.scaleX, t.scaleY);
        // the game leaves out the two when they are the same
        if (std::abs(t.rotationX - t.rotationY) < .01f) fmt::format_to(std::back_inserter(s), ",6,{:.3f}", t.rotationX);
        else fmt::format_to(std::back_inserter(s), ",131,{:.3f},132,{:.3f}", t.rotationX, t.rotationY);
        fmt::format_to(std::back_inserter(s), ",21,{},41,1,43,{:.0f}a{:.3f}a{:.3f}a0a0,24,{},25,{},121,1,64,1,67,1", ids.at({p.color.a, p.glow}), c.h > 180 ? c.h - 360 : c.h, c.s, c.v, options.zLayer, p.order + 1);
        if (out.group > 0) fmt::format_to(std::back_inserter(s), ",57,{}", out.group);
        if (options.highDetail) s += ",103,1";
        s += ';';
    }
    if (auto made = editor->createObjectsFromString(s, true, true)) out.objects = made;
    out.channels = static_cast<int>(ids.size());
    if (!out.objects->count()) return out;
    editor->addToUndoList(UndoObject::createWithArray(out.objects, UndoCommand::Paste), false);
    editor->updateLevelColors();
    editor->updateObjectColors(out.objects);
    return out;
}

} // namespace studio
