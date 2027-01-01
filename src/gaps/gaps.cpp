#include "limits.hpp"
#include "record.hpp"
#include <Geode/Geode.hpp>
#include <Geode/modify/EditorUI.hpp>
#include <Geode/ui/NineSlice.hpp>
#include <Geode/ui/TextInput.hpp>
#include <thread>

using namespace geode::prelude;

namespace eut {

static constexpr ccColor3B kBack{30, 18, 74}, kPanel{20, 12, 50}, kCard{42, 28, 96}, kButton{92, 70, 184}, kOff{66, 54, 110}, kActive{232, 78, 150}, kPink{255, 143, 190}, kYellow{255, 208, 80}, kGreen{110, 230, 150}, kText{196, 186, 232}, kWhite{255, 255, 255};

static void say(std::string const& text, bool good = false) { Notification::create(text, good ? NotificationIcon::Success : NotificationIcon::Info)->show(); }
static std::string number(double v, int places = 3) {
    auto s = fmt::format("{:.{}f}", v, places);
    if (s.find('.') != s.npos) s.erase(s.find_last_not_of('0') + 1);
    if (s.ends_with('.')) s.pop_back();
    return s == "-0" ? "0" : s;
}
static std::string rateText(double tps) { return tps ? fmt::format("{:.0f} TPS", tps) : "no TPS"; }

// == the level

// what the portals to the left did
struct Before { Setup setup; bool down = false, dual = false; float portalY = 105; };
static Before before(LevelEditorLayer* editor, float x) {
    auto s = editor->m_levelSettings;
    static constexpr int speeds[] = {1, 0, 2, 3, 4}; // of the games Speed, which starts with the normal one
    Before now{{std::clamp(s->m_startMode, 0, 7), speeds[std::clamp(static_cast<int>(s->m_startSpeed), 0, 4)], s->m_startMini}, s->m_isFlipped, s->m_startDual};
    std::vector<GameObject*> all;
    for (auto o : CCArrayExt<GameObject*>(editor->m_objects)) if (o->getPositionX() < x && !o->m_isNoTouch) all.push_back(o);
    std::stable_sort(all.begin(), all.end(), [](auto a, auto b) { return a->getPositionX() < b->getPositionX(); });
    // shortcut: every portal to the left counts, also one that you fly past. Set it by hand in the panel when that is wrong
    for (auto o : all) {
        auto mode = [&](int m) { now.setup.mode = m, now.portalY = o->getPositionY(); };
        switch (o->m_objectType) {
            case GameObjectType::CubePortal: mode(sim::Cube); break;
            case GameObjectType::ShipPortal: mode(sim::Ship); break;
            case GameObjectType::BallPortal: mode(sim::Ball); break;
            case GameObjectType::UfoPortal: mode(sim::Ufo); break;
            case GameObjectType::WavePortal: mode(sim::Wave); break;
            case GameObjectType::RobotPortal: mode(sim::Robot); break;
            case GameObjectType::SpiderPortal: mode(sim::Spider); break;
            case GameObjectType::SwingPortal: mode(sim::Swing); break;
            case GameObjectType::MiniSizePortal: now.setup.mini = true; break;
            case GameObjectType::RegularSizePortal: now.setup.mini = false; break;
            case GameObjectType::InverseGravityPortal: now.down = true; break;
            case GameObjectType::NormalGravityPortal: now.down = false; break;
            case GameObjectType::GravityTogglePortal: now.down = !now.down; break;
            case GameObjectType::DualPortal: now.dual = true; break;
            case GameObjectType::SoloPortal: now.dual = false; break;
            default: switch (o->m_objectID) {
                case 200: now.setup.speed = 0; break;
                case 201: now.setup.speed = 1; break;
                case 202: now.setup.speed = 2; break;
                case 203: now.setup.speed = 3; break;
                case 1334: now.setup.speed = 4; break;
                default: break;
            }
        }
    }
    return now;
}
static sim::State startOf(Setup const& setup, Before const& was, CCPoint at) {
    sim::State s;
    auto& p = s.p[0];
    p = setup.player();
    p.x = p.lastX = at.x, p.y = p.lastY = std::max(at.y, 90 + p.side() * .5f), p.down = was.down;
    p.ground = p.ground2 = !setup.flies() && p.y < 91 + p.side() * .5f;
    bool const free = setup.mode == sim::Cube || setup.mode == sim::Robot; // no ceiling
    s.lastMode = setup.flies() ? sim::Ship : free ? sim::Cube : static_cast<sim::Mode>(setup.mode);
    s.height = free ? 1e6f : setup.flies() ? 300.f : setup.mode == sim::Ball ? 240.f : 270.f;
    s.portalY[0] = was.portalY;
    s.middle = std::max(90.f, std::floor((was.portalY - s.height * .5f) / 30) * 30) + s.height * .5f;
    s.lastHi = s.middle + s.height * .5f;
    return s;
}
static bool deadly(GameObject* o) { return o->m_objectType == GameObjectType::Hazard || o->m_objectType == GameObjectType::AnimatedHazard; }
static sim::Rect boxOf(GameObject* o) {
    float const r = o->m_objectRadius * std::max(std::abs(o->m_scaleX), std::abs(o->m_scaleY)); // saws are round
    if (r > 0) return {o->getPositionX() - r, o->getPositionY() - r, o->getPositionX() + r, o->getPositionY() + r};
    auto const b = o->getObjectRect();
    return {b.getMinX(), b.getMinY(), b.getMaxX(), b.getMaxY()};
}
static CCPoint middleOfScreen(LevelEditorLayer* editor) { return editor->m_objectLayer->convertToNodeSpace(CCDirector::get()->getWinSize() / 2); }

// `columns` things of that kind with exactly that much room between them, the left end of it at `at`. slopes go up to the right
static Ref<CCArray> makeGap(LevelEditorLayer* editor, CCPoint at, double gap, int columns, int kind) {
    std::string s;
    float const wide = kind == LongSlopes ? 60 : 30, up = wide * riseOf(kind); // of one column
    for (int i = 0; i < columns; i++) for (int top : {0, 1})
        s += fmt::format("1,{},2,{},3,{}{};", std::array{1, 8, 289, 291}[kind], at.x + wide * (i + .5f), at.y - 90 + up * i + (top ? 60 : -60), !top || kind == Blocks ? "" : kind == Spikes ? ",5,1" : ",4,1,5,1");
    Ref<CCArray> made = editor->createObjectsFromString(s, true, true);
    if (!made) return CCArray::create();
    double const lo = at.y - gap / 2;
    for (auto o : CCArrayExt<GameObject*>(made)) { // by their real hitboxes, those of spikes are not in the middle
        float const y = up * std::floor((o->getPositionX() - at.x) / wide); // how much higher that column is
        bool const top = o->getPositionY() > at.y + y;
        auto const box = boxOf(o);
        double const by = top ? lo + y + gap - box.y0 : lo + y + up - box.y1;
        editor->m_editorUI->moveObject(o, {0, static_cast<float>(by)});
    }
    editor->addToUndoList(UndoObject::createWithArray(made, UndoCommand::Paste), false);
    editor->updateObjectColors(made);
    return made;
}

// == the panel, it was the mod 8ro's Editor Utils

struct Search {
    std::atomic<bool> stop = false, done = false;
    Found found;
    std::chrono::steady_clock::time_point began = std::chrono::steady_clock::now();
    std::thread thread;
    ~Search() { stop = true; if (thread.joinable()) thread.join(); }
};

class Panel : public CCLayer {
    static constexpr float kWidth = 224, kHeight = 191, kLeft = 8, kInner = kWidth - 2 * kLeft; // undo stays free above it
    static inline Setup s_setup = [] { Setup s; auto m = Mod::get(); s.mode = std::clamp(m->getSavedValue<int>("gaps-mode", sim::Wave), 0, 7), s.speed = std::clamp(m->getSavedValue<int>("gaps-speed", 1), 0, 4), s.mini = m->getSavedValue<bool>("gaps-mini"), s.tps = std::clamp(m->getSavedValue<double>("gaps-tps", 240), kLeastTps, kMaxTps); return s; }();
    static inline int s_tab = 0, s_columns = 4;
    static inline double s_gap = Mod::get()->getSavedValue<double>("gaps-gap", 12);
    static inline int s_kind = Blocks;
    static inline std::string s_said; // by the last search
    static inline CCPoint s_at{70, 187};

    EditorUI* m_ui = nullptr;
    CCNode* m_body = nullptr;
    CCMenu* m_menu = nullptr;
    CCDrawNode* m_draw = nullptr;
    CCLabelBMFont *m_answer = nullptr, *m_detail = nullptr, *m_status = nullptr;
    float m_y = 0;
    bool m_dirty = true, m_redraw = true, m_closing = false;
    std::optional<CCPoint> m_start, m_end, m_dragged;
    std::optional<Gap> m_gap; // the last one that was made or measured
    std::unique_ptr<Search> m_search;
    std::vector<std::array<float, 3>> m_path;

public:
    static Panel* create(EditorUI* ui) {
        auto p = new Panel();
        p->m_ui = ui;
        p->init();
        p->autorelease();
        return p;
    }
#ifdef GEOSTUDIO_SELFTEST
    static std::string said() { return s_said; }
    static void set(Setup const& s, double gap) { s_setup = s, s_gap = gap; }
#endif
    void shut() {
        m_draw->removeFromParent();
        removeFromParent();
    }

private:
    bool init() override {
        if (!CCLayer::init()) return false;
        setID("gap-tools"_spr);
        setContentSize({kWidth, kHeight});
        setPosition(s_at);
        ignoreAnchorPointForPosition(false);
        setAnchorPoint({0, .5f});
        // glow, border and a light that falls from the top, like Genie has it
        for (auto [grow, color, opacity] : {std::tuple{14.f, kActive, 22}, {8.f, kActive, 45}, {3.f, kPink, 255}, {0.f, kBack, 255}}) addChildAtPosition(box({kWidth + grow, kHeight + grow}, color, .4f + grow / 60, static_cast<GLubyte>(opacity)), Anchor::Center, {0, 0}, false);
        auto light = CCLayerGradient::create({120, 70, 220, 120}, {120, 70, 220, 0});
        light->setContentSize({kWidth - 6, 80});
        light->setPosition({3, kHeight - 82});
        addChild(light);
        m_draw = CCDrawNode::create();
        m_draw->m_bUseArea = false;
        m_draw->setID("drawing"_spr);
        m_ui->m_editorLayer->m_objectLayer->addChild(m_draw, 10001);
        setTouchEnabled(true);
        scheduleUpdate();
        return true;
    }
    void onExit() override {
        auto m = Mod::get();
        m->setSavedValue("gaps-mode", s_setup.mode), m->setSavedValue("gaps-speed", s_setup.speed), m->setSavedValue("gaps-mini", s_setup.mini), m->setSavedValue("gaps-tps", s_setup.tps), m->setSavedValue("gaps-gap", s_gap);
        m_search.reset();
        CCLayer::onExit();
    }
    // nothing behind the panel gets the click, and it can be dragged by its title
    void registerWithTouchDispatcher() override { CCTouchDispatcher::get()->addTargetedDelegate(this, -600, true); }
    bool ccTouchBegan(CCTouch* touch, CCEvent*) override {
        if (!isVisible()) return false;
        auto const at = convertToNodeSpace(touch->getLocation());
        if (!CCRect{0, 0, kWidth, kHeight}.containsPoint(at)) return false;
        m_dragged.reset();
        if (at.y > kHeight - 24) m_dragged = getPosition() - touch->getLocation();
        return true;
    }
    void ccTouchMoved(CCTouch* touch, CCEvent*) override {
        if (!m_dragged) return;
        auto const win = CCDirector::get()->getWinSize();
        auto const to = *m_dragged + touch->getLocation();
        s_at = CCPoint{std::clamp(to.x, 0.f, win.width - kWidth), std::clamp(to.y, kHeight / 2, win.height - kHeight / 2)};
        setPosition(s_at);
    }

    void update(float) override {
        if (m_closing) return shut();
        auto editor = m_ui->m_editorLayer;
        setVisible(editor->m_playbackMode == PlaybackMode::Not);
        m_draw->setVisible(isVisible());
        if (m_search && m_search->done) {
            auto const& f = m_search->found;
            double const seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - m_search->began).count();
            s_said = f.tps ? fmt::format("{} is the lowest that has a way.\n{} clicks, found in {:.1f} s", rateText(f.tps), f.clicks, seconds) : "Found no way, at any TPS";
            m_path = std::move(m_search->found.path);
            m_search.reset();
            m_dirty = true;
        }
        if (std::exchange(m_dirty, false)) build(); // not from inside of its own buttons
        if (m_status && m_search) m_status->setString(fmt::format("Looking for a way, {:.0f} s", std::chrono::duration<double>(std::chrono::steady_clock::now() - m_search->began).count()).c_str());
        if (std::exchange(m_redraw, false)) mark();
    }

    // == parts

    static NineSlice* box(CCSize size, ccColor3B color, float corner = .3f, GLubyte opacity = 255) {
        auto b = NineSlice::create("square02b_001.png");
        b->setScaleMultiplier(corner);
        b->setContentSize(size);
        b->setColor(color);
        b->setOpacity(opacity);
        return b;
    }
    static CCNode* fitted(CCNode* node, float size) {
        node->setScale(size / std::max(node->getContentWidth(), node->getContentHeight()));
        return node;
    }
    // everything in the panel stands on one of these
    void card(float x, float top, float width, float height, ccColor3B color = kCard) {
        auto b = box({width, height}, color, .22f);
        b->setPosition({x + width / 2, top - height / 2});
        m_body->addChild(b);
    }
    CCLabelBMFont* text(std::string const& s, float x, ccColor3B color = kText, float width = kInner - 12, float scale = .58f, char const* font = "chatFont.fnt") {
        auto l = CCLabelBMFont::create(s.c_str(), font);
        l->setAnchorPoint({0, .5f});
        l->setPosition({x, m_y});
        l->setColor(color);
        l->limitLabelWidth(width, scale, .1f);
        m_body->addChild(l);
        return l;
    }
    static CCLabelBMFont* align(CCLabelBMFont* l, float anchor) { return l->setAnchorPoint({anchor, .5f}), l; }
    // sticks out a bit: dark edge below and shiny on top
    CCMenuItem* button(std::string const& name, float x, float width, std::function<void()> f, bool strong = false, CCNode* picture = nullptr, float height = 17) {
        auto node = CCNode::create();
        node->setContentSize({width, height});
        auto const color = strong ? kActive : kButton;
        node->addChildAtPosition(box({width, height}, {static_cast<GLubyte>(color.r / 2), static_cast<GLubyte>(color.g / 2), static_cast<GLubyte>(color.b / 2)}, .2f), Anchor::Center, {0, -1.5f}, false);
        node->addChildAtPosition(box({width, height}, color, .2f), Anchor::Center, {0, 0}, false);
        node->addChildAtPosition(box({width - 4, height / 2 - 1}, kWhite, .12f, 30), Anchor::Center, {0, height / 4 - 1}, false);
        if (picture && name.starts_with('#')) node->addChildAtPosition(picture, Anchor::Center, {0, 0}, false); // just that
        else {
            auto l = CCLabelBMFont::create(name.c_str(), "bigFont.fnt");
            l->limitLabelWidth(width - (picture ? 22 : 8), .33f, .1f);
            node->addChildAtPosition(l, Anchor::Center, {picture ? 7.f : 0.f, 1}, false);
            if (picture) node->addChildAtPosition(picture, Anchor::Center, {-l->getScaledContentWidth() / 2 - 2, 0}, false);
        }
        auto item = CCMenuItemExt::createSpriteExtra(node, [this, f](auto) { f(); m_dirty = m_redraw = true; });
        item->setPosition({x + width / 2, m_y});
        item->setID(name.starts_with('#') ? name.substr(1) : name);
        m_menu->addChild(item);
        return item;
    }
    void input(double value, float x, float width, std::function<void(double)> f) {
        auto in = TextInput::create(width / .7f, "0", "chatFont.fnt");
        in->setScale(.7f);
        in->getBGSprite()->setColor(kPanel);
        in->getBGSprite()->setOpacity(255);
        in->getBGSprite()->setContentHeight(18 / .7f / in->getBGSprite()->getScale()); // as high as the buttons
        in->setCommonFilter(CommonFilter::Float);
        in->setString(number(value, 5));
        in->setPosition({x + width / 2, m_y});
        in->setCallback([this, f](std::string const& s) { if (auto v = numFromString<double>(s)) f(*v), answer(), m_redraw = true; });
        m_body->addChild(in);
    }

    // == what is in it

    void build() {
        if (m_body) m_body->removeFromParent();
        m_answer = m_detail = m_status = nullptr;
        m_body = CCNode::create();
        addChild(m_body, 1);
        m_menu = CCMenu::create();
        m_menu->setPosition({0, 0});
        m_body->addChild(m_menu, 1);

        m_y = kHeight - 13;
        auto logo = fitted(CCSprite::create("gaps.png"_spr), 17);
        logo->setAnchorPoint({.5f, .5f}), logo->setPosition({17, m_y});
        m_body->addChild(logo);
        text("Gap Tools", 29, kWhite, 150, .42f, "bigFont.fnt");
        auto x = CCMenuItemExt::createSpriteExtra(fitted(CCSprite::createWithSpriteFrameName("GJ_closeBtn_001.png"), 18), [this](auto) { m_closing = true; });
        x->setPosition({kWidth - 14, m_y});
        x->setID("X");
        m_menu->addChild(x);

        m_y -= 22;
        card(kLeft, m_y + 10, kInner, 20, kPanel); // the tabs
        for (int i = 0; i < 3; i++) {
            char const* name = std::array{"Limits", "Gaps", "Pathfinder"}[i];
            float const width = (kInner - 4) / 3, left = kLeft + 2 + width * i;
            if (i == s_tab) { button(name, left, width, [] {}, true, nullptr, 16); continue; }
            auto l = CCLabelBMFont::create(name, "bigFont.fnt");
            l->setColor(kText);
            l->setScale(.33f);
            auto node = CCNode::create();
            node->setContentSize({width, 16});
            node->addChildAtPosition(l, Anchor::Center, {0, 1}, false);
            auto item = CCMenuItemExt::createSpriteExtra(node, [this, i](auto) { s_tab = i, m_dirty = m_redraw = true; });
            item->setPosition({left + width / 2, m_y});
            item->setID(name);
            m_menu->addChild(item);
        }
        m_y -= 22;
        static constexpr char const* icons[] = {"icon", "ship", "ball", "bird", "dart", "robot", "spider", "swing"};
        button(kModes[s_setup.mode], kLeft, 66, [] { s_setup.mode = (s_setup.mode + 1) % 8; }, false, fitted(CCSprite::createWithSpriteFrameName(fmt::format("gj_{}Btn_on_001.png", icons[s_setup.mode]).c_str()), 13));
        button(kSpeedNames[s_setup.speed], 78, 34, [] { s_setup.speed = (s_setup.speed + 1) % 5; });
        button("Mini", 116, 36, [] { s_setup.mini = !s_setup.mini; }, s_setup.mini);
        input(s_setup.tps, 156, 42, [](double v) { s_setup.tps = std::clamp(v, kLeastTps, kMaxTps); });
        align(text("TPS", kWidth - kLeft, kText, 22), 1);
        m_y -= 13; // the top of what is in the tab, it goes down to 8
        if (s_tab == 0) limits();
        else if (s_tab == 1) gaps();
        else finder();
        geode::cocos::handleTouchPriorityWith(m_body, -601, true);
    }
    void limits() {
        auto const l = limitsOf(s_setup);
        double const t = s_setup.tps, step = s_setup.forward() / t;
        std::vector<std::pair<char const*, std::string>> rows;
        auto row = [&](char const* name, std::string value) { rows.emplace_back(name, std::move(value)); };
        row("Hitbox", fmt::format("{}, middle {}", number(s_setup.player().side()), number(s_setup.mode == sim::Wave ? 3 : s_setup.mode == sim::Spider ? 8.1 : 9)));
        row("Forward", fmt::format("{} a tick, {} a second", number(step, 5), number(s_setup.forward(), 1)));
        if (l.up) row("Up", fmt::format("{} a tick, {} a second", number(l.up / t, 5), number(l.up, 1)));
        if (l.down) row("Down", fmt::format("{} a tick, {} a second", number(l.down / t, 5), number(l.down, 1)));
        if (l.height) row(s_setup.mode == sim::Ufo ? "One click up" : "Highest jump", fmt::format("{} = {} blocks", number(l.height, 1), number(l.height / 30, 2)));
        if (l.length) row("Longest jump", fmt::format("{} = {} blocks", number(l.length, 1), number(l.length / 30, 2)));
        if (l.air) row("Time in the air", fmt::format("{} s, {:.0f} ticks", number(l.air), l.air * t));
        float const top = m_y, low = 38, each = (top - low - 4) / rows.size(); // above the two at the bottom
        card(kLeft, top, kInner, top - low);
        for (size_t i = 0; i < rows.size(); i++) {
            m_y = top - 2 - each * (i + .5f);
            if (i % 2) card(kLeft + 3, m_y + each / 2, kInner - 6, each, kBack);
            text(rows[i].first, kLeft + 7, kText, 75);
            align(text(rows[i].second, kWidth - kLeft - 7, kWhite, 122), 1);
        }
        for (int kind : {Blocks, Spikes}) {
            float const x = kLeft + kind * (kInner + 4) / 2, width = (kInner - 4) / 2;
            card(x, low - 4, width, low - 12, kPanel);
            m_y = low - 10;
            align(text(kind == Blocks ? "Tightest gap, blocks" : "Tightest gap, spikes", x + width / 2, kText, width - 8, .5f), .5f);
            m_y = low - 21;
            align(text(number(leastGap(s_setup, kind), 4), x + width / 2, kYellow, width - 8, .42f, "bigFont.fnt"), .5f);
        }
    }
    // what the gap in the box takes
    void answer() {
        if (!m_answer) return;
        double const tps = tpsOf(s_setup, s_gap, s_kind), room = s_gap - 2 * s_setup.half(s_kind);
        bool const wave = s_setup.mode == sim::Wave;
        m_answer->setString(tps ? rateText(tps).c_str() : "Impossible");
        m_answer->setColor(tps ? kGreen : kPink);
        m_answer->limitLabelWidth(88, .5f, .1f);
        m_detail->setString((!tps ? fmt::format("needs more than {}", number(2 * s_setup.half(s_kind)))
            : fmt::format("{}{} free around the {}", wave && tps > kLeastTps ? fmt::format("{:.0f} to be safe\n", std::min(2 * tps, kMaxTps)) : "", number(room, 5), wave && !s_kind ? "middle" : "hitbox")).c_str());
        m_detail->limitLabelWidth(98, .52f, .1f);
    }
    static CCNode* picture(int kind) {
        static constexpr int ids[] = {1, 8, 289, 291}; // like kKinds
        auto s = CCSprite::createWithSpriteFrameName(ObjectToolbox::sharedState()->intKeyToFrame(ids[kind]));
        return s ? fitted(s, kind == LongSlopes ? 19 : 14) : nullptr;
    }
    void gaps() {
        auto editor = m_ui->m_editorLayer;
        card(kLeft, m_y, kInner, 46);
        m_y -= 12;
        text("Height", kLeft + 6);
        input(s_gap, 48, 58, [](double v) { s_gap = std::clamp(v, .001, 3000.); });
        button("Tightest for TPS", 112, 98, [] { s_gap = std::ceil(leastGap(s_setup, s_kind) * 1e4) / 1e4; });
        m_y -= 22;
        for (int kind = 0; kind < 4; kind++) button(std::string("#") + kKinds[kind], kLeft + 6 + 28 * kind, 25, [kind] { s_kind = kind; }, kind == s_kind, picture(kind), 18);
        text("Long", 131);
        button("-", 156, 16, [] { s_columns = std::max(1, s_columns - 1); });
        align(text(fmt::format("{}", s_columns), 183, kWhite, 18), .5f);
        button("+", 194, 16, [] { s_columns = std::min(100, s_columns + 1); });
        m_y -= 15;
        card(kLeft, m_y, kInner, 29, kPanel);
        m_y -= 14.5f;
        m_answer = text(" ", kLeft + 8, kGreen, 88, .5f, "bigFont.fnt");
        m_detail = align(text(" ", kWidth - kLeft - 8), 1);
        m_detail->setAlignment(kCCTextAlignmentRight);
        answer();
        m_y -= 26;
        button("Make it here", kLeft, 102, [this, editor] {
            auto at = middleOfScreen(editor);
            at = CCPoint{std::round(at.x / 30) * 30, std::round(at.y / 15) * 15};
            auto made = makeGap(editor, at, s_gap, s_columns, s_kind);
            measure(made);
            if (m_gap && std::abs(m_gap->hi - m_gap->lo - s_gap) > .0005) say(fmt::format("The game rounded it to {}", number(m_gap->hi - m_gap->lo, 5)));
        }, true);
        button("Measure selected", 114, 102, [this] {
            auto chosen = m_ui->getSelectedObjects();
            if (!measure(chosen)) return say("Select what is above and below the gap");
            s_gap = m_gap->hi - m_gap->lo, s_kind = m_gap->kind;
        });
        m_y -= 17;
        align(text(m_gap ? fmt::format("This gap goes from y {} to {}", number(m_gap->lo, 4), number(m_gap->hi, 4)) : "It gets made in the middle of the screen", kWidth / 2, m_gap ? kYellow : kText, kInner, .52f), .5f);
    }
    bool measure(CCArray* objects) {
        std::vector<Edge> all;
        if (objects) for (auto o : CCArrayExt<GameObject*>(objects)) if (!o->m_isNoTouch && (deadly(o) || o->m_objectType == GameObjectType::Solid || o->m_objectType == GameObjectType::Breakable || o->m_objectType == GameObjectType::Slope)) {
            Edge e{boxOf(o), deadly(o)};
            if (o->m_objectType == GameObjectType::Slope) {
                sim::Object const s{.slope = static_cast<uint8_t>(o->m_slopeDirection)};
                e.top = s.top(), e.rise = (e.box.y1 - e.box.y0) / (e.box.x1 - e.box.x0) * (o->m_slopeUphill ? 1 : -1);
            }
            all.push_back(e);
        }
        if (all.size() > 2000) all.resize(2000);
        auto gap = tightest(std::move(all));
        if (gap) m_gap = gap;
        return gap.has_value();
    }
    void finder() {
        auto editor = m_ui->m_editorLayer;
        card(kLeft, m_y, kInner, 37);
        m_y -= 12;
        button("Start here", kLeft + 5, 97, [this, editor] {
            m_start = middleOfScreen(editor), m_path.clear();
            double const tps = s_setup.tps;
            s_setup = before(editor, m_start->x).setup, s_setup.tps = tps;
        });
        button("End here", 114, 97, [this, editor] { m_end = middleOfScreen(editor), m_path.clear(); });
        m_y -= 16;
        align(text(m_start ? fmt::format("x {:.0f}, y {:.1f}", m_start->x, m_start->y) : "the middle of the screen", 61.5f, m_start ? kGreen : kText, 95, .52f), .5f);
        align(text(m_end ? fmt::format("x {:.0f}", m_end->x) : "not set", 162.5f, m_end ? kGreen : kText, 95, .52f), .5f);
        m_y -= 20;
        button(m_search ? "Stop" : "Find a way", kLeft, kInner, [this] { m_search ? m_search.reset() : go(); }, true);
        m_y -= 12;
        card(kLeft, m_y, kInner, 28, kPanel);
        m_y -= 14;
        m_status = align(text(m_search ? "Looking for a way" : s_said.empty() ? "Tells the lowest TPS that gets through, up to\n1,000,000. Triggers do not run here." : s_said, kWidth / 2, s_said.empty() || m_search ? kText : kYellow), .5f);
        m_status->setAlignment(kCCTextAlignmentCenter);
        m_y -= 25;
        button("Whole level with Genie", kLeft, kInner, [this] {
            auto genie = Loader::get()->getLoadedMod("genie.bot");
            if (!genie) return say("This one needs the mod Genie");
            genie->setSavedValue("find-path", true);
            m_ui->onPause(nullptr);
            for (CCNode* in : {static_cast<CCNode*>(CCScene::get()), static_cast<CCNode*>(m_ui->m_editorLayer), static_cast<CCNode*>(m_ui)})
                if (auto pause = in->getChildByType<EditorPauseLayer>(0)) return pause->onSaveAndPlay(nullptr);
            say("Could not save the level, open the pause menu and play it there");
        }, false, fitted(CCSprite::createWithSpriteFrameName("gj_robotBtn_on_001.png"), 13));
        m_y -= 14.5f;
        align(text("Saves and plays it, its path is in the editor after", kWidth / 2, kText, kInner, .48f), .5f);
    }
    void go() {
        if (!m_start || !m_end || m_end->x < m_start->x + 30) return say("Set a start and an end to the right of it");
        if (m_end->x > m_start->x + 6000) return say("Too long, take a part of up to 200 blocks or the whole level");
        auto editor = m_ui->m_editorLayer;
        auto const was = before(editor, m_start->x);
        if (was.dual) say("Only looks at the first player here");
        genie::g.tps = 240; // of the recording, not of the search
        genie::Recorder tape;
        tape.still(editor, m_start->x, m_end->x + 60, kSpeeds[s_setup.speed]);
        auto const state = startOf(s_setup, was, *m_start);
        int const until = static_cast<int>(std::find_if(tape.w.frames.begin(), tape.w.frames.end(), [&](auto& f) { return f.x >= m_end->x; }) - tape.w.frames.begin());
        m_path.clear(), s_said.clear();
        m_search = std::make_unique<Search>();
        m_search->thread = std::thread([&s = *m_search, w = std::move(tape.w), state, until] { s.found = findWay(w, state, until, s.stop); s.done = true; });
    }

    void mark() {
        m_draw->clear();
        for (auto [at, color] : {std::pair{m_start, ccColor4F{.4f, 1, .6f, .8f}}, {m_end, ccColor4F{1, .4f, .6f, .8f}}}) if (at) {
            m_draw->drawSegment({at->x, 90}, {at->x, std::max(500.f, at->y + 200)}, .6f, color);
            if (color.g == 1) m_draw->drawDot(*at, 3, color);
        }
        if (m_gap && s_tab == 1) { // the hitbox where it has to go through
            float const up = (m_gap->x1 - m_gap->x0) * m_gap->rise;
            CCPoint const at{(m_gap->x0 + m_gap->x1) / 2, (m_gap->lo + m_gap->hi + up) / 2};
            for (float y : {m_gap->lo, m_gap->hi}) m_draw->drawSegment({m_gap->x0, y}, {m_gap->x1, y + up}, .08f, {1, .8f, .3f, 1});
            for (auto [half, color] : {std::pair{s_setup.player().side() * .5f, ccColor4F{1, .3f, .5f, 1}}, {s_setup.mode == sim::Wave ? 1.5f : s_setup.mode == sim::Spider ? 4.05f : 4.5f, ccColor4F{.3f, .8f, 1, 1}}}) {
                CCPoint corners[] = {at + CCPoint{-half, -half}, at + CCPoint{half, -half}, at + CCPoint{half, half}, at + CCPoint{-half, half}};
                m_draw->drawPolygon(corners, 4, {0, 0, 0, 0}, .08f, color);
            }
        }
        for (size_t i = 1, from = 0; i < m_path.size(); i++) { // up to a million points a second
            CCPoint const a{m_path[from][0], m_path[from][1]}, b{m_path[i][0], m_path[i][1]};
            if (ccpDistance(a, b) < .4f && i + 1 < m_path.size()) continue;
            if (ccpDistance(a, b) < 90) m_draw->drawSegment(a, b, m_path[i][2] ? .8f : .5f, m_path[i][2] ? ccColor4F{1, .6f, .75f, 1} : ccColor4F{.7f, .45f, .6f, 1}); // or it is a teleport
            from = i;
        }
    }
};

#ifdef GEOSTUDIO_SELFTEST
std::string panelSaid() { return Panel::said(); }
void panelSet(Setup const& s, double gap) { Panel::set(s, gap); }
#endif
void togglePanel() {
    auto editor = LevelEditorLayer::get();
    if (!editor || !editor->m_editorUI) return;
    if (auto p = static_cast<Panel*>(editor->m_editorUI->getChildByID("gap-tools"_spr))) p->shut();
    else editor->m_editorUI->addChild(Panel::create(editor->m_editorUI), 1000);
}

struct $modify(UtilsUI, EditorUI) {
    static void onModify(auto& self) { (void)self.setHookPriorityAfterPost("EditorUI::init", "geode.node-ids"); }

    bool init(LevelEditorLayer* editor) {
        if (!EditorUI::init(editor)) return false;
        if (m_positionSlider && Mod::get()->getSettingValue<bool>("show-percentage")) {
            auto percent = CCLabelBMFont::create("", "bigFont.fnt");
            percent->setScale(.3f);
            percent->setPosition(m_positionSlider->m_groove->getPosition() + CCPoint{0, -13});
            percent->setID("percentage"_spr);
            m_positionSlider->addChild(percent, 10); // hides together with it
            schedule(schedule_selector(UtilsUI::showPercent), .05f);
            showPercent(0);
        }
        if (!Mod::get()->getSettingValue<bool>("gap-tools-enabled")) return true;
        addEventListener(KeybindSettingPressedEventV3(Mod::get(), "keybind-gap-tools"), [](Keybind const&, bool down, bool repeat, double) { if (down && !repeat) togglePanel(); });
        auto sprite = CircleButtonSprite::createWithSprite("gaps.png"_spr, 1.05f, CircleBaseColor::Pink);
        sprite->setScale(.55f);
        auto item = CCMenuItemExt::createSpriteExtra(sprite, [](auto) { togglePanel(); });
        item->setID("gap-tools-open"_spr);
        if (auto menu = getChildByID("undo-menu")) {
            menu->addChild(item);
            menu->updateLayout();
#if GEODE_COMP_GD_VERSION > 22081
            if (m_positionSlider) m_positionSlider->setPositionX(m_positionSlider->getPositionX() + 9); // there is one more button left of it now
#endif
            return true;
        }
        auto menu = CCMenu::createWithItem(item);
        menu->setPosition({130, CCDirector::get()->getWinSize().height - 20});
        addChild(menu, 10);
        return true;
    }

    // of the middle of the screen, the way the game counts it: a level ends 340 behind its last object
    // shortcut: an end trigger that stops the level earlier doesn't count, look for it when someone needs that
    void showPercent(float) {
        auto label = typeinfo_cast<CCLabelBMFont*>(m_positionSlider->getChildByID("percentage"_spr));
        if (!label || !m_editorLayer || !m_editorLayer->m_objectLayer) return;
        float const length = m_editorLayer->getLastObjectX() + 340;
        label->setString(fmt::format("{:.2f}%", std::clamp(middleOfScreen(m_editorLayer).x / length * 100, 0.f, 100.f)).c_str());
    }
};

} // namespace eut
