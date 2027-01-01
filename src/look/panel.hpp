// A card over the editor with parts in it. Either it floats and the editor stays usable, or it is alone: everything behind it is dark and waits
#pragma once
#include "look.hpp"
#include <Geode/ui/Layout.hpp>
#include <Geode/ui/TextInput.hpp>
#include <Geode/utils/Keyboard.hpp>

namespace look {

class Panel : public CCLayer {
public:
    static inline std::vector<Panel*> all; // that are open, the newest is the last
    static bool over(CCPoint at) { return std::any_of(all.begin(), all.end(), [&](Panel* p) { return p->isVisible() && (p->m_alone || onScreen(p).containsPoint(at)); }); }
    bool alone() const { return m_alone; }
    void close() { m_closing = true; } // not at once, as it often is one of its own buttons that does it

protected:
    CCSize m_size;
    CCNode* m_body = nullptr;
    CCMenu* m_menu = nullptr;
    float m_y = 0; // the middle of the row that gets made
    bool m_dirty = true, m_closing = false, m_alone = false;
    std::optional<CCPoint> m_dragged;
    struct Held { CCRect at; std::function<void(CCPoint)> f; };
    std::vector<Held> m_holds; // what does something while the mouse moves on it
    std::optional<Held> m_held;

    virtual void build() = 0;
    virtual void tick(float) {}
    virtual void wheel(float) {} // up is less than 0
    virtual bool key(enumKeyCodes, geode::KeyboardModifier) { return false; } // only when it is alone
    virtual void moved(CCPoint) {}

    bool setup(std::string const& id, CCSize size, CCPoint at, CCPoint anchor, bool alone) {
        if (!CCLayer::init()) return false;
        m_size = size, m_alone = alone;
        setID(id), setContentSize(size), setPosition(at);
        ignoreAnchorPointForPosition(false), setAnchorPoint(anchor);
        if (alone) {
            auto const win = CCDirector::get()->getWinSize();
            auto dark = CCLayerColor::create({8, 6, 14, 150}, win.width * 3, win.height * 3);
            dark->setPosition({-win.width, -win.height}), addChild(dark, -1);
        }
        setTouchEnabled(true);
        scheduleUpdate();
        addEventListener(geode::ScrollWheelEvent(), [this](double, double y) {
            if (!isVisible() || all.empty() || (!m_alone && !onScreen(this).containsPoint(mouse())) || (m_alone && all.back() != this)) return geode::ListenerResult::Propagate;
            wheel(y > 0 ? 1.f : -1.f);
            return geode::ListenerResult::Stop;
        }, -1100);
        if (alone) addEventListener(geode::KeyboardInputEvent(), [this](geode::KeyboardInputData& d) {
            if (all.empty() || all.back() != this || d.action == geode::KeyboardInputData::Action::Release) return geode::ListenerResult::Propagate;
            if (key(d.key, d.modifiers)) return geode::ListenerResult::Stop;
            if (d.key == KEY_Escape) return close(), geode::ListenerResult::Stop;
            return CCIMEDispatcher::sharedDispatcher()->hasDelegate() ? geode::ListenerResult::Propagate : geode::ListenerResult::Stop;
        }, -1100);
        if (moves) setScale(.94f), runAction(CCEaseOut::create(CCScaleTo::create(.12f, 1), 2));
        return true;
    }
    void onEnter() override { CCLayer::onEnter(); all.push_back(this); }
    void onExit() override { std::erase(all, this); CCLayer::onExit(); }

    // nothing behind it gets the click, and it can be dragged by its title
    int priority() const { return m_alone ? -700 : -600; }
    void registerWithTouchDispatcher() override { CCTouchDispatcher::get()->addTargetedDelegate(this, priority(), true); }
    bool ccTouchBegan(CCTouch* touch, CCEvent*) override {
        if (!isVisible()) return false;
        auto const at = convertToNodeSpace(touch->getLocation());
        m_dragged.reset(), m_held.reset();
        if (!CCRect{0, 0, m_size.width, m_size.height}.containsPoint(at)) { if (m_alone) close(); return m_alone; }
        for (auto& h : m_holds) if (h.at.containsPoint(at)) { m_held = h, m_held->f(at - h.at.origin); return true; }
        if (at.y > m_size.height - 24 && !m_alone) m_dragged = getPosition() - touch->getLocation();
        return true;
    }
    void ccTouchMoved(CCTouch* touch, CCEvent*) override {
        if (m_held) return m_held->f(convertToNodeSpace(touch->getLocation()) - m_held->at.origin);
        if (!m_dragged) return;
        auto const win = CCDirector::get()->getWinSize();
        auto const to = *m_dragged + touch->getLocation(), a = getAnchorPoint();
        setPosition({std::clamp(to.x, a.x * m_size.width, win.width - (1 - a.x) * m_size.width), std::clamp(to.y, a.y * m_size.height, win.height - (1 - a.y) * m_size.height)});
        moved(getPosition());
    }
    void ccTouchEnded(CCTouch*, CCEvent*) override { m_held.reset(); }
    void ccTouchCancelled(CCTouch*, CCEvent*) override { m_held.reset(); }

    void update(float dt) override {
        if (m_closing) return removeFromParent();
        if (std::exchange(m_seen, revision) != revision) m_dirty = true;
        tick(dt);
        if (std::exchange(m_dirty, false)) { // not from inside of its own buttons
            if (m_body) m_body->removeFromParent();
            m_holds.clear();
            addChild(m_body = CCNode::create(), 1);
            m_menu = CCMenu::create();
            m_menu->setPosition({0, 0}), m_body->addChild(m_menu, 1);
            CCPoint const middle{m_size.width / 2, m_size.height / 2};
            put(shadow(m_size), middle - CCPoint{0, 2}), put(rounded(m_size + CCSize{1, 1}, kLine, 6.5f), middle), put(rounded(m_size, kCard, 6), middle);
            build();
            geode::cocos::handleTouchPriorityWith(m_body, priority() - 1, true);
        }
    }

    // == parts. they stand in the row at m_y

    template <class T> T* put(T* n, CCPoint at) { return n->setPosition(at), m_body->addChild(n), n; }
    void card(float x, float top, float width, float height, ccColor3B color = kDark, float corner = 4) { put(rounded({width, height}, color, corner), {x + width / 2, top - height / 2}); }
    static void fit(geode::Label* l, float width, float size) { l->setScale(std::min(size / 10, width / std::max(l->getContentWidth(), 1.f))); }
    geode::Label* text(std::string const& s, float x, ccColor3B color, float width, float size = 6.4f, bool bold = false) {
        auto l = put(look::text(s, size, color, bold, width), {x, m_y});
        l->setAnchorPoint({0, .5f});
        return l;
    }
    static geode::Label* align(geode::Label* l, float anchor) { return l->setAnchorPoint({anchor, .5f}), l; }
    CCMenuItem* item(CCNode* node, std::string const& id, CCPoint at, std::function<void()> f, float grows = 1.06f) {
        auto i = geode::cocos::CCMenuItemExt::createSpriteExtra(node, [this, f](auto) { f(); m_dirty = true; });
        i->m_scaleMultiplier = grows;
        i->setPosition(at), i->setID(id);
        return m_menu->addChild(i), i;
    }
    // a name that starts with # is only its id, then just the picture shows
    CCMenuItem* button(std::string const& name, float x, float width, std::function<void()> f, bool strong = false, CCNode* picture = nullptr, float height = 16, bool flat = false) {
        auto node = CCNode::create();
        node->setContentSize({width, height});
        if (!flat || strong) node->addChildAtPosition(rounded({width, height}, strong ? kAccent : kButton, 3.5f), geode::Anchor::Center, {0, 0}, false);
        if (picture && name.starts_with('#')) node->addChildAtPosition(picture, geode::Anchor::Center, {0, 0}, false);
        else {
            auto l = look::text(name, 6.6f, strong ? kOn : flat ? kFaint : kText, strong, width - (picture ? 22 : 8));
            node->addChildAtPosition(l, geode::Anchor::Center, {picture ? 8.f : 0.f, 0}, false);
            if (picture) node->addChildAtPosition(picture, geode::Anchor::Center, {-l->getScaledContentWidth() / 2 - 2, 0}, false);
        }
        return item(node, name.starts_with('#') ? name.substr(1) : name, {x + width / 2, m_y}, std::move(f));
    }
    CCMenuItem* iconButton(char const* picture, std::string const& id, float x, std::function<void()> f, float size = 11, ccColor3B c = kText) { return button("#" + id, x - 8, 16, std::move(f), false, icon(picture, size, c), 16, true); }
    void title(std::string const& s, CCNode* picture = nullptr) {
        m_y = m_size.height - 13;
        if (picture) put(picture, {17, m_y});
        text(s, picture ? 29 : 12, kStrong, 150, 8.6f, true);
        iconButton("close", "X", m_size.width - 15, [this] { close(); });
    }
    // one of them is on
    void choices(std::vector<std::string> const& names, int on, float x, float width, std::function<void(int)> f) {
        card(x, m_y + 10, width, 20);
        float const each = (width - 4) / names.size();
        for (int i = 0; i < static_cast<int>(names.size()); i++) button(names[i], x + 2 + each * i, each, [f, i] { f(i); }, i == on, nullptr, 16, true);
    }
    CCMenuItem* toggle(std::string const& id, bool on, float right, std::function<void(bool)> f, bool can = true) {
        auto node = CCNode::create();
        node->setContentSize({22, 12});
        node->addChildAtPosition(rounded({22, 12}, on ? kAccent : kButton, 6, can ? 255 : 110), geode::Anchor::Center, {0, 0}, false);
        node->addChildAtPosition(rounded({8, 8}, on ? kOn : kFaint, 4, can ? 255 : 110), geode::Anchor::Center, {on ? 5.f : -5.f, 0}, false);
        return item(node, id, {right - 11, m_y}, [f, on] { f(!on); });
    }
    // from 0 to 1, with its value in it
    void slider(float x, float width, float value, std::string const& shown, std::function<void(float)> f) {
        float const full = width * std::clamp(value, 0.f, 1.f);
        card(x, m_y + 6.5f, width, 13, kDark, 3);
        if (full > 3) put(rounded({full, 13}, kSoft, 3, 125), {x + full / 2, m_y});
        put(rounded({1.4f, 8}, kStrong, .7f, 210), {x + std::clamp(full - 1.3f, 2.f, width - 2), m_y});
        bool const left = value > .6f; // where the handle isn't
        align(text(shown, left ? x + 6 : x + width - 5, kStrong, width - 10, 5.9f, true), left ? 0 : 1);
        m_holds.push_back({{x, m_y - 6.5f, width, 13}, [this, f, width](CCPoint at) { f(std::clamp(at.x / width, 0.f, 1.f)), m_dirty = true; }});
    }
    geode::TextInput* field(std::string const& value, std::string const& hint, float x, float width, std::function<void(std::string const&)> f, bool left = true) {
        card(x, m_y + 8, width, 16, kField);
        auto in = geode::TextInput::create(CCSize{width, 16}, hint, "studio.fnt"_spr);
        in->hideBG(), in->setFontScale(.64f), in->setPlaceholderScale(.64f);
        in->setTextColor({kStrong.r, kStrong.g, kStrong.b, 255}), in->setPlaceholderColor({kFaint.r, kFaint.g, kFaint.b, 255}), in->setCaretColor({kAccent.r, kAccent.g, kAccent.b, 255});
        in->setPadding({5, 0});
        if (left) in->setAlignment(geode::Label::Alignment::Left);
        in->setCommonFilter(geode::CommonFilter::Any), in->setString(value), in->setID(hint);
        in->setCallback([f](std::string const& s) { f(s); });
        return put(in, {x + width / 2, m_y});
    }

private:
    int m_seen = revision;
};

} // namespace look
