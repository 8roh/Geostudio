// The parts that everything of Geostudio is made of
#pragma once
#include "theme.hpp"
#include <Geode/ui/NineSlice.hpp>

namespace look {
using namespace cocos2d;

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
#ifdef GEOSTUDIO_SELFTEST
inline std::optional<CCPoint> testMouse;
#endif
inline CCPoint mouse() {
#ifdef GEOSTUDIO_SELFTEST
    if (testMouse) return *testMouse;
#endif
    auto const win = CCDirector::get()->getWinSize();
    auto gl = CCEGLView::get();
    auto const m = gl->getMousePosition() / gl->getFrameSize();
    return {m.x * win.width, (1 - m.y) * win.height};
}
inline CCRect onScreen(CCNode* n) {
    auto const a = n->convertToWorldSpace({0, 0}), b = n->convertToWorldSpace(n->getContentSize());
    return {std::min(a.x, b.x), std::min(a.y, b.y), std::abs(b.x - a.x), std::abs(b.y - a.y)};
}

// a key, with its left middle at 0, 0
inline CCNode* cap(std::string const& key) {
    auto node = CCNode::create();
    auto l = text(key, 5.6f, kStrong, true);
    CCSize const size{std::max(11.f, l->getScaledContentWidth() + 7), 10};
    for (auto [c, down] : {std::pair{kDark, .9f}, {kButton, 0.f}}) { auto b = rounded(size, c, 3); b->setPosition({size.width / 2, -down}), node->addChild(b); }
    l->setPosition({size.width / 2, 0}), node->addChild(l);
    node->setContentSize({size.width, 0});
    return node;
}
// "What it is (its key)\nand more about it" next to something, always on the screen
inline CCNode* tip(std::string const& s, CCRect next, bool beside = false) {
    auto const end = s.find('\n');
    std::string title = s.substr(0, end), key;
    if (auto const k = title.rfind(" ("); k != std::string::npos && title.ends_with(')')) key = title.substr(k + 2, title.size() - k - 3), title.resize(k);
    auto node = CCNode::create();
    auto put = [&](CCNode* n, CCPoint at) { n->setPosition(at), node->addChild(n); };
    auto name = text(title, 6.6f, kStrong, true), more = text(end == std::string::npos ? "" : s.substr(end + 1), 5.8f, kFaint);
    more->setMaxWidth(170 / .58f);
    auto const button = key.empty() ? nullptr : cap(key);
    float const high = end == std::string::npos ? 0 : more->getScaledContentHeight() + 3, wide = name->getScaledContentWidth() + (button ? 5 + button->getContentWidth() : 0);
    CCSize const size{std::max(wide, high > 0 ? more->getScaledContentWidth() : 0) + 14, high + 19};
    put(shadow(size), {0, -2}), put(rounded(size + CCSize{1, 1}, kLine, 5.5f), {0, 0}), put(rounded(size, kDark, 5), {0, 0});
    float const left = -size.width / 2 + 7, top = size.height / 2;
    name->setAnchorPoint({0, .5f}), put(name, {left, top - 9.5f});
    if (button) put(button, {left + 5 + name->getScaledContentWidth(), top - 9.5f});
    if (high > 0) more->setAnchorPoint({0, 1}), put(more, {left, top - 17});
    auto const win = CCDirector::get()->getWinSize();
    bool const above = next.getMinY() < 90;
    CCPoint at{next.getMidX(), above ? next.getMaxY() + size.height / 2 + 5 : next.getMinY() - size.height / 2 - 5};
    if (beside) at = CCPoint{next.getMidX() < win.width / 2 ? next.getMaxX() + size.width / 2 + 8 : next.getMinX() - size.width / 2 - 8, next.getMidY()};
    node->setPosition({std::clamp(at.x, size.width / 2 + 4, win.width - size.width / 2 - 4), std::clamp(at.y, size.height / 2 + 4, win.height - size.height / 2 - 4)});
    if (moves) node->setScale(.9f), node->runAction(CCEaseOut::create(CCScaleTo::create(.1f, 1), 2));
    return node;
}
} // namespace look
