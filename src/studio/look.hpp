// How everything of Geostudio that isn't a window of the game looks: the Studio and the Gap Tools
#pragma once
#include <Geode/Geode.hpp>
#include <Geode/ui/NineSlice.hpp>

namespace look {
using namespace cocos2d;

inline constexpr ccColor3B kCard{35, 32, 44}, kDark{23, 21, 30}, kField{13, 11, 18}, kLine{68, 62, 86}, kButton{57, 52, 72}, kAccent{236, 78, 152}, kSoft{142, 100, 236}, kText{236, 233, 245}, kFaint{154, 147, 176}, kOff{92, 87, 110}, kWhite{255, 255, 255}, kGood{110, 232, 160}, kWarn{255, 176, 84};

// sizes are in points everywhere, the pictures are a lot bigger. without this they flicker when they get small
inline void smooth(CCTexture2D* t) {
    if (!t || t->hasMipmaps()) return;
    t->generateMipmap();
    ccTexParams p{GL_LINEAR_MIPMAP_LINEAR, GL_LINEAR, GL_CLAMP_TO_EDGE, GL_CLAMP_TO_EDGE};
    t->setTexParameters(&p);
}
inline CCSprite* icon(char const* name, float size, ccColor3B c = kText) {
    auto s = CCSprite::create(fmt::format("{}/st-{}.png", geode::Mod::get()->getID(), name).c_str());
    if (!s) s = CCSprite::create();
    smooth(s->getTexture());
    s->setScale(size / std::max(s->getContentWidth(), 1.f)), s->setColor(c);
    return s;
}
// `inset` of the picture stays as it is and gets `corner` big, the middle gets stretched
inline geode::NineSlice* slice(char const* name, CCSize size, ccColor3B c, GLubyte alpha, float inset, float corner) {
    auto const file = fmt::format("{}/st-{}.png", geode::Mod::get()->getID(), name);
    smooth(CCTextureCache::get()->addImage(file.c_str(), false));
    auto b = geode::NineSlice::create(file, {}, {inset, inset, inset, inset});
    b->setScaleMultiplier(corner / inset);
    b->setContentSize(size), b->setColor(c), b->setOpacity(alpha);
    return b;
}
inline geode::NineSlice* rounded(CCSize size, ccColor3B c, float corner = 3, GLubyte alpha = 255) { return slice("round", size, c, alpha, 6, std::min({corner, size.width / 2, size.height / 2})); }
inline geode::NineSlice* shadow(CCSize size, GLubyte alpha = 150) { return slice("shadow", size + CCSize{16, 16}, {0, 0, 0}, alpha, 14, 11); }
inline geode::Label* text(std::string const& s, float size, ccColor3B c = kText, bool bold = false, float width = 1000) {
    auto const font = bold ? "studio-bold.fnt"_spr : "studio.fnt"_spr;
    auto l = geode::Label::create(s, font);
    smooth(CCTextureCache::get()->addImage(std::string(l->getFont()->getAtlasName()).c_str(), false));
    l->setColor(c), l->setScale(std::min(size / 10, width / std::max(l->getContentWidth(), 1.f)));
    return l;
}
} // namespace look
