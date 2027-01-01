#include "structures.hpp"
#include "text.hpp"
#include <look/panel.hpp>
#include <utils/Path.hpp>
#include <Geode/modify/EditorUI.hpp>
#include <Geode/ui/Notification.hpp>
#include <Geode/utils/file.hpp>

using namespace geode::prelude;

namespace structures {

using namespace look;
static constexpr float kGround = 90; // the text of the game counts y from the ground

static void say(std::string const& s, NotificationIcon icon = NotificationIcon::Info) { Notification::create(s, icon)->show(); }
static std::string objectsOf(size_t n) { return fmt::format("{} object{}", n, n == 1 ? "" : "s"); }
static std::string colorsOf(std::string const& text) { auto const at = text.find(";#"); return at == std::string::npos ? "" : text.substr(at + 1); }

// what the editor itself uses
static bool overEditor(EditorUI* ui, CCPoint at) {
    if (Panel::over(at)) return true;
    if (!ui->isVisible()) return false;
    if (auto bar = ui->getChildByID("background-sprite"); bar && bar->isVisible() && at.y < onScreen(bar).getMaxY()) return true;
    auto look = [&](auto& self, CCNode* n) -> bool {
        if (!n->isVisible()) return false;
        if (auto i = typeinfo_cast<CCMenuItem*>(n)) return i->isEnabled() && onScreen(i).containsPoint(at);
        return std::ranges::any_of(CCArrayExt<CCNode*>(n->getChildren()), [&](CCNode* c) { return self(self, c); });
    };
    return std::ranges::any_of(CCArrayExt<CCNode*>(ui->getChildren()), [&](CCNode* c) { return typeinfo_cast<CCMenu*>(c) && look(look, c); });
}
// how far it has to go so that its middle is there. by whole blocks, so that it fits to the grid like before
// shortcut: always blocks of 30, ask the grid controls when someone pastes with another size
static CCPoint way(std::vector<Object> const& all, CCPoint to, bool free) {
    auto const b = box(all);
    CCPoint const by{to.x - static_cast<float>(b.x()), to.y - kGround - static_cast<float>(b.y())};
    return free ? by : CCPoint{std::round(by.x / 30) * 30, std::round(by.y / 30) * 30};
}
static CCArray* make(EditorUI* ui, std::vector<Object> const& all, std::string const& colors) {
    auto made = ui->pasteObjects(write(all) + colors, !colors.empty(), false);
    if (!made || !made->count()) return nullptr;
    ui->deselectAll();
    ui->selectObjects(made, true);
    ui->updateButtons();
    return made;
}
static std::string selected(EditorUI* ui, bool colors) {
    auto all = ui->getSelectedObjects();
    return all && all->count() ? std::string(ui->copyObjects(all, colors, true)) : "";
}

bool pasteAtMouse(std::string const& text, bool colors) {
    auto ui = EditorUI::get();
    if (!ui || !Mod::get()->getSettingValue<bool>("paste-at-mouse")) return false;
    auto const at = mouse();
    auto const win = CCDirector::get()->getWinSize();
    if (!CCRect{0, 0, win.width, win.height}.containsPoint(at) || overEditor(ui, at)) return false;
    auto const all = read(text);
    if (all.empty()) return false;
    auto const by = way(all, ui->m_editorLayer->m_objectLayer->convertToNodeSpace(at), false);
    return make(ui, moved(all, by.x, by.y), colors ? colorsOf(text) : "");
}

// == at the mouse until it is done

class Stamp;
static Stamp* s_stamp = nullptr;
class Stamp : public CCLayer {
    EditorUI* m_ui = nullptr;
    std::vector<Object> m_all;
    std::string m_colors;
    Ref<CCSprite> m_ghost;
    Ref<GameObject> m_first; // of the ghost, it has to be where the first one will be
    CCDrawNode* m_mark = nullptr;
    CCNode* m_hint = nullptr;
    bool m_closing = false, m_free = false;
    int m_placed = 0;

public:
    static void start(EditorUI* ui, std::string const& text) {
        auto all = read(text);
        if (all.empty()) return say("There is nothing to stamp yet, copy something first");
        if (s_stamp) s_stamp->removeFromParent();
        auto s = new Stamp();
        s->m_ui = ui, s->m_all = std::move(all), s->m_colors = colorsOf(text);
        s->init(), s->autorelease();
        ui->addChild(s, 900);
    }
    void leave() { m_closing = true; }

private:
    bool init() override {
        if (!CCLayer::init()) return false;
        s_stamp = this;
        setID("stamp"_spr);
        setTouchEnabled(true);
        scheduleUpdate();
        show(), help();
        addEventListener(KeyboardInputEvent(), [this](KeyboardInputData& d) {
            bool const down = d.action != KeyboardInputData::Action::Release;
            if (d.key == KEY_LeftShift || d.key == KEY_RightShift || d.key == KEY_Shift) return m_free = down, ListenerResult::Propagate;
            if (!down || CCIMEDispatcher::sharedDispatcher()->hasDelegate() || (d.modifiers & KeyboardModifier::Control) == KeyboardModifier::Control) return ListenerResult::Propagate;
            switch (d.key) {
                case KEY_Escape: leave(); break;
                case KEY_Q: m_all = turned(m_all, -90), show(); break;
                case KEY_E: m_all = turned(m_all, 90), show(); break;
                case KEY_F: m_all = flipped(m_all, false), show(); break;
                case KEY_G: m_all = flipped(m_all, true), show(); break;
                default: return ListenerResult::Propagate;
            }
            return ListenerResult::Stop;
        }, -1050);
        addEventListener(MouseInputEvent(), [this](MouseInputData& d) {
            if (d.button != MouseInputData::Button::Right) return ListenerResult::Propagate;
            leave();
            return ListenerResult::Stop;
        }, -1050);
        return true;
    }
    void onExit() override {
        if (m_ghost) m_ghost->removeFromParent();
        if (m_mark) m_mark->removeFromParent(), m_mark = nullptr;
        if (s_stamp == this) s_stamp = nullptr;
        CCLayer::onExit();
    }
    void show() {
        if (m_ghost) m_ghost->removeFromParent();
        auto objects = CCArray::create();
        // shortcut: shows the first 500 of them, more would be slow to turn
        m_ghost = m_ui->spriteFromObjectString(write(m_all), false, false, 500, objects, nullptr, nullptr);
        m_first = objects->count() ? typeinfo_cast<GameObject*>(objects->objectAtIndex(0)) : nullptr;
        auto in = m_ui->m_editorLayer->m_objectLayer;
        if (!m_mark) m_mark = CCDrawNode::create(), m_mark->m_bUseArea = false, in->addChild(m_mark, 10002);
        if (!m_ghost) return;
        m_ghost->setCascadeOpacityEnabled(true), m_ghost->setOpacity(170);
        in->addChild(m_ghost, 10001);
    }
    void help() {
        auto const win = CCDirector::get()->getWinSize();
        addChild(m_hint = CCNode::create());
        std::vector<CCNode*> parts;
        float w = 14;
        auto add = [&](CCNode* n, float wide, float gap) { n->setPosition({w, 0}), n->setAnchorPoint({0, .5f}), parts.push_back(n), w += wide + gap; };
        for (auto [key, what] : {std::pair{"Click", "Place"}, {"Q", ""}, {"E", "Turn"}, {"F", ""}, {"G", "Flip"}, {"Shift", "Anywhere"}, {"Esc", "Done"}}) {
            auto k = cap(key);
            add(k, k->getContentWidth(), *what ? 4 : 2);
            if (*what) { auto l = look::text(what, 6.2f, kText); add(l, l->getScaledContentWidth(), 9); }
        }
        w += 5;
        for (auto [n, y] : {std::pair<CCNode*, float>{shadow({w, 20}), -2}, {rounded({w + 1, 21}, kLine, 6.5f), 0}, {rounded({w, 20}, kCard, 6), 0}}) n->setPosition({w / 2, y}), m_hint->addChild(n);
        for (auto p : parts) m_hint->addChild(p);
        auto bar = m_ui->getChildByID("background-sprite");
        m_hint->setPosition({(win.width - w) / 2, (bar ? onScreen(bar).getMaxY() : 84) + 34});
    }
    CCPoint target() const { return m_ui->m_editorLayer->m_objectLayer->convertToNodeSpace(mouse()); }
    void update(float) override {
        if (m_closing || m_ui->m_editorLayer->m_playbackMode != PlaybackMode::Not) return removeFromParent();
        bool const on = !overEditor(m_ui, mouse());
        m_mark->clear();
        if (m_ghost) m_ghost->setVisible(on);
        if (!on || !m_ghost) return;
        auto const by = way(m_all, target(), m_free);
        auto const b = box(m_all);
        ccColor4F const line{kAccent.r / 255.f, kAccent.g / 255.f, kAccent.b / 255.f, .9f};
        CCRect const r{static_cast<float>(b.x0) + by.x - 15, static_cast<float>(b.y0) + by.y + kGround - 15, static_cast<float>(b.x1 - b.x0) + 30, static_cast<float>(b.y1 - b.y0) + 30};
        CCPoint corners[] = {r.origin, {r.getMaxX(), r.getMinY()}, {r.getMaxX(), r.getMaxY()}, {r.getMinX(), r.getMaxY()}};
        for (int i = 0; i < 4; i++) m_mark->drawSegment(corners[i], corners[(i + 1) % 4], .5f / m_mark->getParent()->getScale(), line);
        if (!m_first || !m_first->getParent()) return m_ghost->setPosition({r.getMidX(), r.getMidY()});
        CCPoint const to{static_cast<float>(number(*get(m_all[0], "2"))) + by.x, static_cast<float>(number(*get(m_all[0], "3"))) + by.y + kGround};
        auto const now = m_ghost->getParent()->convertToNodeSpace(m_first->getParent()->convertToWorldSpace(m_first->getPosition()));
        m_ghost->setPosition(m_ghost->getPosition() + to - now);
    }
    void registerWithTouchDispatcher() override { CCTouchDispatcher::get()->addTargetedDelegate(this, -590, true); }
    bool ccTouchBegan(CCTouch* t, CCEvent*) override {
        if (overEditor(m_ui, t->getLocation())) return false;
        auto const by = way(m_all, m_ui->m_editorLayer->m_objectLayer->convertToNodeSpace(t->getLocation()), m_free);
        if (make(m_ui, moved(m_all, by.x, by.y), m_colors)) m_placed++;
        return true;
    }
};
void stamp(std::string const& text) { if (auto ui = EditorUI::get()) Stamp::start(ui, text); }

// == saved ones: a text file each, so that they can be given to others

static std::filesystem::path folder() { return be::stdPath(Mod::get()->getSaveDir()) / "structures"; }
struct Saved { std::string name, text; size_t count = 0; std::filesystem::path file; Ref<CCTexture2D> picture; bool drawn = false; };
static std::vector<Saved> s_copied;
void copied(std::string const& text) {
    auto const n = read(text).size();
    if (!n) return;
    std::erase_if(s_copied, [&](auto& c) { return c.text == text; });
    s_copied.insert(s_copied.begin(), {objectsOf(n), text, n});
    if (s_copied.size() > 24) s_copied.pop_back();
}
static std::vector<Saved> load() {
    std::vector<std::pair<std::filesystem::file_time_type, Saved>> all;
    std::error_code e;
    for (auto const& f : std::filesystem::directory_iterator(folder(), e)) {
        if (f.path().extension() != ".txt") continue;
        auto text = geode::utils::file::readString(be::utf8(f.path()));
        if (text.isErr()) continue;
        auto const n = read(text.unwrap()).size();
        if (n) all.push_back({f.last_write_time(e), {be::utf8(f.path().stem()), text.unwrap(), n, f.path()}});
    }
    std::ranges::stable_sort(all, [](auto& a, auto& b) { return a.first > b.first; });
    std::vector<Saved> out;
    for (auto& [_, s] : all) out.push_back(std::move(s));
    return out;
}
std::vector<std::pair<std::string, std::string>> saved() {
    std::vector<std::pair<std::string, std::string>> out;
    for (auto& s : load()) out.emplace_back(s.name, s.text);
    return out;
}
static std::filesystem::path fileFor(std::string name) { // one that is free, and that Windows allows
    for (auto& c : name) if (static_cast<unsigned char>(c) < 32 || std::string_view("<>:\"/\\|?*").contains(c)) c = '-';
    while (!name.empty() && (name.back() == ' ' || name.back() == '.')) name.pop_back();
    if (name.size() > 60) name.resize(60);
    if (name.empty()) name = "Structure";
    auto at = [&](std::string const& s) { return folder() / std::filesystem::path(std::u8string(s.begin(), s.end()) + u8".txt"); };
    auto file = at(name);
    for (int i = 2; std::filesystem::exists(file); i++) file = at(fmt::format("{} {}", name, i));
    return file;
}
static std::filesystem::path save(std::string const& name, std::string const& text) {
    std::error_code e;
    std::filesystem::create_directories(folder(), e);
    auto const file = fileFor(name);
    if (auto r = geode::utils::file::writeString(be::utf8(file), text); r.isErr()) return say(fmt::format("Could not save it: {}", r.unwrapErr()), NotificationIcon::Error), std::filesystem::path();
    return file;
}

static Ref<CCTexture2D> photo(EditorUI* ui, std::string const& text) {
    auto sprite = ui->spriteFromObjectString(text, false, false, 250, nullptr, nullptr, nullptr);
    if (!sprite) return nullptr;
    constexpr float side = 64;
    auto const size = sprite->getContentSize();
    auto paper = CCRenderTexture::create(static_cast<int>(side), static_cast<int>(side), kCCTexture2DPixelFormat_RGBA8888);
    if (!paper || size.width < 1 || size.height < 1) return nullptr;
    sprite->setAnchorPoint({.5f, .5f}), sprite->setPosition({side / 2, side / 2}), sprite->setScale(std::min(2.f, (side - 4) / std::max(size.width, size.height)));
    paper->beginWithClear(0, 0, 0, 0), sprite->visit(), paper->end();
    return paper->getSprite()->getTexture();
}

struct Repeat { int times = 3; double x = 30, y = 0, turn = 0, scale = 1; };
class Library : public Panel {
    static constexpr float kWide = 232, kHigh = 217, kLeft = 8, kIn = kWide - 2 * kLeft;
    static inline int s_tab = 0;
    static inline CCPoint s_at{70, 184};
    static inline Repeat s_repeat;
    EditorUI* m_ui = nullptr;
    std::vector<Saved> m_saved;
    std::string m_query, m_name;
    int m_from = 0, m_chosen = -1;
    bool m_sure = false, m_focus = false;
    Ref<CCDrawNode> m_mark;

public:
    static Library* create(EditorUI* ui) {
        auto p = new Library();
        p->m_ui = ui, p->m_saved = load(), p->m_mark = CCDrawNode::create(), p->m_mark->m_bUseArea = false;
        p->setup("structures"_spr, {kWide, kHigh}, s_at, {0, .5f}, false);
        p->autorelease();
        return p;
    }
    void again() { m_saved = load(), m_chosen = -1, m_from = 0, s_tab = 0, m_dirty = true; }

private:
    std::vector<Saved>& list() { return s_tab ? s_copied : m_saved; }
    void moved(CCPoint to) override { s_at = to; }
    void wheel(float by) override { m_from = std::max(0, m_from + static_cast<int>(by)), m_dirty = true; }
    void onExit() override { m_mark->removeFromParent(); Panel::onExit(); }
    void tick(float) override {
        setVisible(m_ui->m_editorLayer->m_playbackMode == PlaybackMode::Not && m_ui->isVisible());
        for (auto& s : list()) if (!s.drawn && s_tab < 2) { s.drawn = true, s.picture = photo(m_ui, s.text), m_dirty = true; break; } // one each frame, the big ones take a moment
        m_mark->clear();
        if (s_tab != 2 || !isVisible()) return;
        if (!m_mark->getParent()) m_ui->m_editorLayer->m_objectLayer->addChild(m_mark, 10001);
        auto const from = bounds();
        if (!from) return;
        for (int i = 1; i <= std::min(s_repeat.times, 300); i++) { // where the copies go
            float const a = -static_cast<float>(s_repeat.turn) * i, s = static_cast<float>(std::pow(s_repeat.scale, i)) / 2;
            CCPoint const middle = CCPoint{from->getMidX() + static_cast<float>(s_repeat.x) * i, from->getMidY() + static_cast<float>(s_repeat.y) * i};
            CCPoint c[4];
            for (int k = 0; k < 4; k++) c[k] = middle + CCPoint{(k == 1 || k == 2 ? 1 : -1) * from->size.width * s, (k > 1 ? 1 : -1) * from->size.height * s}.rotateByAngle({0, 0}, CC_DEGREES_TO_RADIANS(a));
            for (int k = 0; k < 4; k++) m_mark->drawSegment(c[k], c[(k + 1) % 4], .5f / m_mark->getParent()->getScale(), {kAccent.r / 255.f, kAccent.g / 255.f, kAccent.b / 255.f, .85f});
        }
    }
    std::optional<CCRect> bounds() const { // of what is selected
        std::optional<CCRect> r;
        for (auto o : CCArrayExt<GameObject*>(m_ui->getSelectedObjects())) {
            auto const b = o->boundingBox();
            if (!r) { r = b; continue; }
            CCPoint const lo{std::min(r->getMinX(), b.getMinX()), std::min(r->getMinY(), b.getMinY())};
            r = CCRect{lo.x, lo.y, std::max(r->getMaxX(), b.getMaxX()) - lo.x, std::max(r->getMaxY(), b.getMaxY()) - lo.y};
        }
        return r;
    }

    void build() override {
        title("Structures", icon("structures", 13, kAccent));
        m_y -= 20;
        choices({"Saved", "Copied", "Repeat"}, s_tab, kLeft, kIn, [this](int i) { s_tab = i, m_from = 0, m_chosen = -1, m_sure = false; });
        m_y -= 19;
        if (s_tab == 2) return repeats();
        if (s_tab == 0) {
            auto in = field(m_query, "Search", kLeft, 118, [this](std::string const& s) { m_query = s, m_from = 0, m_chosen = -1, m_focus = m_dirty = true; });
            if (std::exchange(m_focus, false)) in->focus();
            button("Save selected", kLeft + 122, kIn - 122, [] { saveSelected(); }, true);
            m_y -= 12;
        } else m_y += 10;
        cards(m_y);
    }
    void cards(float top) {
        auto& all = list();
        std::vector<int> shown;
        for (int i = 0; i < static_cast<int>(all.size()); i++) {
            auto lower = [](std::string s) { for (auto& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c))); return s; };
            if (s_tab || lower(all[i].name).contains(lower(m_query))) shown.push_back(i);
        }
        constexpr int across = 4;
        constexpr float side = (kIn - 3 * 4) / across, high = side + 9;
        int const rows = (static_cast<int>(shown.size()) + across - 1) / across;
        m_from = std::clamp(m_from, 0, std::max(0, rows - 2));
        float const low = 30;
        if (shown.empty()) {
            m_y = (top + low) / 2 + 6;
            char const* const empty[2][2] = {{"Nothing is saved yet", "Select objects and press Save selected"}, {"Nothing was copied yet", "What you copy with Ctrl+C stays here until you close the game"}};
            align(text(all.empty() ? empty[s_tab][0] : "Nothing has that name", kWide / 2, kText, kIn, 6.8f, true), .5f);
            m_y -= 12;
            if (all.empty()) align(text(empty[s_tab][1], kWide / 2, kFaint, kIn - 10, 5.8f), .5f);
        }
        for (int k = m_from * across; k < static_cast<int>(shown.size()) && k < (m_from + 2) * across; k++) {
            int const i = shown[k], x = k % across, y = k / across - m_from;
            auto const& s = all[i];
            auto node = CCNode::create();
            node->setContentSize({side, high});
            bool const on = i == m_chosen;
            auto add = [&](CCNode* n, CCPoint at) { n->setPosition(at), node->addChild(n); };
            if (on) add(rounded({side + 2, side + 2}, kAccent, 5), {side / 2, high - side / 2});
            add(rounded({side, side}, kField, 4), {side / 2, high - side / 2});
            if (s.picture) {
                auto p = CCSprite::createWithTexture(s.picture);
                p->setFlipY(true), p->setScale((side - 6) / p->getContentWidth());
                add(p, {side / 2, high - side / 2});
            }
            auto l = look::text(s.name, 5.6f, on ? kStrong : kFaint, on, side);
            add(l, {side / 2, 4});
            item(node, "structure " + s.name, {kLeft + side / 2 + x * (side + 4), top - high / 2 - y * (high + 3)}, [this, i] { m_chosen = i, m_sure = false, m_name = list()[i].name, stamp(list()[i].text); }, 1.04f);
        }
        if (rows > 2) {
            float const room = 2 * high + 3, part = 2.f / rows;
            put(rounded({2, room * part}, kOff, 1), {kWide - 3.5f, top - room * (static_cast<float>(m_from) / rows + part / 2)});
        }
        m_y = 16;
        if (m_chosen < 0 || m_chosen >= static_cast<int>(all.size())) { text(s_tab ? "Click one to place it again" : "Click one to place it, as often as you like", kLeft + 2, kFaint, kIn, 5.8f); return; }
        auto const& s = all[m_chosen];
        if (s_tab) { text(objectsOf(s.count), kLeft + 2, kFaint, 80, 6); button("Save it", kWide - kLeft - 60, 60, [this] { if (!save(list()[m_chosen].name, list()[m_chosen].text).empty()) again(); }, true); return; }
        if (m_sure) {
            text(fmt::format("Delete {}?", s.name), kLeft + 2, kText, 100);
            button("Keep it", kWide - kLeft - 102, 50, [this] { m_sure = false; });
            button("Delete", kWide - kLeft - 48, 48, [this] { std::error_code e; std::filesystem::remove(list()[m_chosen].file, e); again(); }, true);
            return;
        }
        field(m_name, "Name", kLeft, 96, [this](std::string const& v) { m_name = v; });
        button("Rename", kLeft + 99, 42, [this] {
            if (m_name == list()[m_chosen].name || m_name.empty()) return;
            std::error_code e;
            std::filesystem::rename(list()[m_chosen].file, fileFor(m_name), e);
            if (e) say("Could not rename it", NotificationIcon::Error);
            again();
        });
        text(std::to_string(s.count), kLeft + 146, kFaint, 24, 5.8f);
        iconButton("copy", "Copy structure", kWide - kLeft - 28, [this] { GameManager::get()->m_editorClipboard = list()[m_chosen].text, clipboard::write(list()[m_chosen].text), say("Copied, others can paste it in their editor", NotificationIcon::Success); });
        iconButton("trash", "Delete structure", kWide - kLeft - 9, [this] { m_sure = true; });
    }

    void repeats() {
        auto const now = bounds();
        auto row = [&](char const* name, double value, std::function<void(double)> f) {
            text(name, kLeft + 7, kText, 90);
            field(written(value), name, kLeft + 92, 54, [f](std::string const& s) { if (auto v = numFromString<double>(s)) f(v.unwrap()); }, false)->setCommonFilter(CommonFilter::Float);
        };
        card(kLeft, m_y + 11, kIn, 104);
        row("Copies", s_repeat.times, [](double v) { s_repeat.times = static_cast<int>(std::clamp(v, 1., 500.)); });
        button("-", kLeft + 150, 28, [] { s_repeat.times = std::max(1, s_repeat.times - 1); }), button("+", kLeft + 182, 28, [] { s_repeat.times = std::min(500, s_repeat.times + 1); });
        m_y -= 20;
        row("To the right", s_repeat.x, [](double v) { s_repeat.x = std::clamp(v, -1e5, 1e5); });
        button("Its width", kLeft + 150, 60, [now] { if (now) s_repeat.x = std::round(now->size.width * 100) / 100; });
        m_y -= 20;
        row("Up", s_repeat.y, [](double v) { s_repeat.y = std::clamp(v, -1e5, 1e5); });
        button("Its height", kLeft + 150, 60, [now] { if (now) s_repeat.y = std::round(now->size.height * 100) / 100; });
        m_y -= 20;
        row("Turn by", s_repeat.turn, [](double v) { s_repeat.turn = std::clamp(v, -360., 360.); });
        m_y -= 20;
        row("Size", s_repeat.scale, [](double v) { s_repeat.scale = std::clamp(v, .1, 10.); });
        button("Start again", kLeft + 150, 60, [] { s_repeat = {}; });
        m_y -= 24;
        auto const n = m_ui->getSelectedObjects()->count();
        button("Repeat it", kLeft, kIn, [this] {
            auto const from = read(selected(m_ui, false));
            if (from.empty()) return say("Select what to repeat");
            if (from.size() * s_repeat.times > 20000) return say(fmt::format("That would be {} objects, take fewer copies", from.size() * s_repeat.times));
            if (auto made = make(m_ui, repeat(from, s_repeat.times, {s_repeat.x, s_repeat.y, s_repeat.turn, s_repeat.scale}), "")) say(objectsOf(made->count()), NotificationIcon::Success);
        }, true);
        m_y -= 14;
        align(text(n ? fmt::format("{} selected, the frames show where the copies go", n) : "Select what to repeat", kWide / 2, kFaint, kIn, 5.6f), .5f);
    }
};

static Library* open() { auto ui = EditorUI::get(); return ui ? static_cast<Library*>(ui->getChildByID("structures"_spr)) : nullptr; }
void toggle() {
    if (auto p = open()) return p->close();
    if (auto ui = EditorUI::get(); ui && ui->m_editorLayer->m_playbackMode == PlaybackMode::Not) ui->addChild(Library::create(ui), 1000);
}
bool saveSelected() {
    auto ui = EditorUI::get();
    auto const text = ui ? selected(ui, Mod::get()->getSettingValue<bool>("structures-colors")) : "";
    if (text.empty()) return say("Select what to save first"), false;
    if (save("Structure", text).empty()) return false;
    say("Saved " + objectsOf(read(text).size()), NotificationIcon::Success);
    if (auto p = open()) p->again(); else toggle();
    return true;
}

struct $modify(EditorUI) {
    bool init(LevelEditorLayer* editor) {
        if (!EditorUI::init(editor)) return false;
        auto key = [this](char const* name, std::function<void()> f) {
            addEventListener(KeybindSettingPressedEventV3(Mod::get(), name), [this, f](Keybind const&, bool down, bool repeat, double) {
                if (!down || repeat || !isVisible() || m_editorLayer->m_playbackMode != PlaybackMode::Not || CCIMEDispatcher::sharedDispatcher()->hasDelegate()) return ListenerResult::Propagate;
                f();
                return ListenerResult::Stop;
            });
        };
        key("keybind-structures", [] { toggle(); });
        key("keybind-save-structure", [] { saveSelected(); });
        key("keybind-stamp", [] { stamp(GameManager::get()->m_editorClipboard); });
        key("keybind-cut", [this] {
            if (!getSelectedObjects()->count()) return;
            doCopyObjects(false);
            onDeleteSelected(nullptr);
        });
        return true;
    }
};

} // namespace structures
