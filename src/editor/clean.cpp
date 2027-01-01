// The clean editor: the buttons of the game stay where they are and keep working, they only get another face, and a card behind each group.
// What a button can do is read from what the game does to its picture: it gets grey when there is nothing to do
#include "buttons.hpp"
#include <look/panel.hpp>
#include <pages/pages.hpp>
#include <structures/structures.hpp>
#include <Geode/modify/EditorUI.hpp>
#include <Geode/binding/ButtonSprite.hpp>
#include <Geode/binding/CreateMenuItem.hpp>
#include <alphalaneous.editortab_api/API.hpp>
#include <unordered_set>

using namespace geode::prelude;

namespace editor {

using namespace look;

struct Card { std::vector<char const*> menus; int side; CCNode* node = nullptr; CCRect at; }; // side: -1 left, 1 right, 0 where it is
static std::vector<Card> const kSides = {{{"undo-menu"}, -1}, {{"settings-menu"}, 1}, {{"playback-menu", "playtest-menu"}, -1}, {{"zoom-menu"}, -1}, {{"editor-buttons-menu", "layer-menu"}, 1}, {{"link-menu"}, 0}, {{"show-ui-menu"}, 0}};

class Clean : public CCNode {
    struct Face { Known const* is; ButtonSprite* toggle; Ref<CCMenuItem> item; CCNode* node; CCSize size; int state = -1; };
    struct Flat { Ref<ButtonSprite> is; // the game makes a new back when it is turned on
                 Ref<CCNode> back; NineSlice* node; bool object; Ref<CCLabelBMFont> label; float scale = 1; };
    struct Tab { Ref<CCSprite> is; CCNode* node; GLubyte before; enum { On, Off, Round, Art } kind; int seen = -1; }; // sprites that are a background themselves
    struct Place { Ref<CCNode> menu; float x, gap; };

    EditorUI* m_ui = nullptr;
    bool m_on = false;
    int m_seen = -1;
    std::vector<Face> m_faces;
    std::vector<Flat> m_flats;
    std::vector<Tab> m_tabs;
    std::unordered_set<CCNode*> m_known; // of the two above
    std::vector<Card> m_cards;
    std::vector<Place> m_places; // of the menus, to put them back
    std::vector<Ref<CCNode>> m_own; // buttons that are only there in this look
    CCNode *m_bar = nullptr, *m_tip = nullptr;
    NineSlice *m_track = nullptr, *m_knob = nullptr;
    std::array<CCTexture2D*, 2> m_lit{};
    int m_hover = -1;
    float m_hoverTime = 0, m_wait = 0;
    bool m_names = true;

public:
    static Clean* create(EditorUI* ui) {
        auto c = new Clean();
        c->init(), c->autorelease(), c->m_ui = ui, c->setID("clean"_spr);
        c->schedule(schedule_selector(Clean::step));
        return c;
    }

private:
    CCNode* menu(char const* id) const { return m_ui->getChildByID(id); }
    static void arrange(CCNode* m) { if (m && m->getLayout()) m->updateLayout(); }

    void begin() {
        m_on = true;
        auto add = [&](char const* to, std::string const& id, void (*f)()) {
            if (!menu(to)) return;
            auto node = CCNode::create();
            node->setContentSize({30, 30});
            auto i = CCMenuItemExt::createSpriteExtra(node, [f](auto) { f(); });
            i->setID(id), menu(to)->addChild(i), m_own.push_back(i);
        };
        add("undo-menu", "structures-open"_spr, [] { structures::toggle(); });
        add("settings-menu", "settings-open"_spr, [] { pages::settings(); });
        give("group-summary"_spr, "editor-buttons-menu", "settings-menu"); // there it was alone in a column
        add("settings-menu", "search-open"_spr, [] { pages::search(); });
        for (auto& c : kSides) for (auto id : c.menus) if (auto m = menu(id)) {
            bool const top = id == std::string_view("undo-menu") || id == std::string_view("settings-menu");
            m_places.push_back({m, m->getPositionX(), top ? gap(m, 1) : -1});
        }
        for (auto& k : kKnown) if (auto item = find(m_ui, k)) {
            auto const sprite = typeinfo_cast<CCMenuItemSprite*>(item);
            m_faces.push_back({&k, *k.menu || !sprite ? nullptr : typeinfo_cast<ButtonSprite*>(sprite->getNormalImage()), item, CCNode::create(), item->getContentSize()});
            m_faces.back().node->setID("face"_spr);
            if (!*k.name && *k.menu && std::string_view(k.menu) != "layer-menu") resize(item, {27, 27});
            item->addChild(m_faces.back().node, 100);
        }
        for (auto id : {"undo-menu", "settings-menu", "playback-menu", "playtest-menu", "zoom-menu", "editor-buttons-menu"}) arrange(menu(id));
        m_cards = kSides;
        if (auto s = m_ui->m_positionSlider; s && s->m_groove) {
            s->addChild(m_track = rounded({176, 5}, kDark, 2.5f), -1), m_track->setPosition(s->m_groove->getPosition());
            s->addChild(m_knob = rounded({26, 13}, kAccent, 6.5f), 1);
        }
    }
    void end() {
        m_on = false;
        hideTip();
        for (auto& f : m_faces) {
            f.node->removeFromParent();
            if (auto s = typeinfo_cast<CCMenuItemSprite*>(f.item.data()); s && s->getNormalImage()) s->getNormalImage()->setVisible(true);
            resize(f.item, f.size);
        }
        for (auto& f : m_flats) {
            f.node->removeFromParent(), f.back->setVisible(true);
            if (f.label) f.label->setFntFile("bigFont.fnt"), f.label->setScale(f.scale), f.label->setColor({255, 255, 255});
        }
        for (auto& p : m_places) {
            p.menu->setPositionX(p.x);
            if (p.gap >= 0) gap(p.menu, p.gap);
        }
        m_places.clear();
        for (auto& t : m_tabs) t.node->removeFromParent(), t.is->setOpacity(t.before);
        for (auto& c : m_cards) if (c.node) c.node->removeFromParent();
        for (auto& o : m_own) o->removeFromParent();
        m_faces.clear(), m_flats.clear(), m_tabs.clear(), m_known.clear(), m_cards.clear(), m_own.clear();
        give("group-summary"_spr, "settings-menu", "editor-buttons-menu");
        for (auto id : {"undo-menu", "settings-menu", "playback-menu", "playtest-menu", "zoom-menu", "editor-buttons-menu"}) arrange(menu(id));
        if (m_bar) m_bar->removeFromParent(), m_bar = nullptr;
        if (auto back = typeinfo_cast<CCSprite*>(menu("background-sprite"))) back->setOpacity(200);
        if (m_track) {
            m_track->removeFromParent(), m_knob->removeFromParent(), m_track = m_knob = nullptr;
            slider(255);
            if (auto l = typeinfo_cast<CCLabelBMFont*>(m_ui->m_positionSlider->getChildByID("percentage"_spr))) l->setFntFile("bigFont.fnt"), l->setScale(.3f);
        }
    }
    void onExit() override { CCNode::onExit(); }
    static void resize(CCNode* item, CCSize to) { // its picture stays in the middle
        auto const by = (to - item->getContentSize()) / 2;
        for (auto c : CCArrayExt<CCNode*>(item->getChildren())) c->setPosition(c->getPosition() + by);
        item->setContentSize(to);
    }
    void give(std::string const& id, char const* from, char const* to) {
        auto a = menu(from), b = menu(to);
        Ref item = a ? a->getChildByID(id) : nullptr;
        if (!item || !b) return;
        item->removeFromParentAndCleanup(false), b->addChild(item);
    }
    static float gap(CCNode* m, float to) { // and what it was before
        float was = -1;
        if (auto a = typeinfo_cast<AxisLayout*>(m->getLayout())) was = a->getGap(), a->setGap(to);
        if (auto a = typeinfo_cast<SimpleAxisLayout*>(m->getLayout())) was = a->getGap(), a->setGap(to);
        return was;
    }
    void slider(GLubyte opacity) {
        auto s = m_ui->m_positionSlider;
        s->m_groove->setOpacity(opacity);
        auto thumb = s->getThumb();
        for (auto c : CCArrayExt<CCNode*>(thumb->getChildren())) if (auto p = typeinfo_cast<CCRGBAProtocol*>(c)) p->setOpacity(opacity);
    }

    void step(float dt) {
        bool const want = Mod::get()->getSettingValue<bool>("look-clean");
        if (want != m_on) { if (want) begin(); else end(); }
        if (!m_on || !m_ui->isVisible()) return hideTip();
        if (auto const names = Mod::get()->getSettingValue<bool>("look-names"); names != m_names) m_names = names, m_seen = -1;
        if (std::exchange(m_seen, revision) != revision) { // another theme
            for (auto& f : m_faces) f.state = -1;
            for (auto& t : m_tabs) t.seen = -1;
            for (auto& c : m_cards) if (c.node) c.node->removeFromParent(), c.node = nullptr;
            if (m_bar) m_bar->removeFromParent(), m_bar = nullptr;
            for (int i = 0; i < 2; i++) m_lit[i] = CCTextureCache::get()->addImage(i ? "GJ_button_02-hd.png" : "GJ_button_02.png", false);
            if (m_track) m_track->setColor(kDark), m_knob->setColor(kAccent);
            for (auto id : {"spacer-line-left", "spacer-line-right"}) if (auto l = typeinfo_cast<CCSprite*>(menu(id))) l->setColor(kLine);
        }
        for (auto& o : m_own) { // they go away with the others of their menu
            auto const other = menu(o->getID() == "structures-open"_spr ? "undo-menu" : "settings-menu")->getChildByID(o->getID() == "structures-open"_spr ? "undo-button" : "settings-button");
            o->setVisible(!other || other->isVisible());
        }
        hover(dt);
        for (size_t i = 0; i < m_faces.size(); i++) face(m_faces[i], static_cast<int>(i) == m_hover);
        if ((m_wait -= dt) <= 0) { // all of it takes most of a millisecond, 30 times a second is enough for that
            m_wait = 1 / 30.f;
            for (auto c : CCArrayExt<CCNode*>(m_ui->getChildren())) search(c);
            if (auto mode = alpha::editor_tabs::getMode(alpha::editor_tabs::Edit)) if (auto t = mode->getTab("edit"); t && t->getNode()) // hidden, but shown as a mirror in the edit tab
                for (auto i : CCArrayExt<CCNode*>(t->getNode()->getItems())) search(i);
            std::erase_if(m_tabs, [&](Tab& t) { return t.is->retainCount() == 1 && m_known.erase(t.is.data()); });
            std::erase_if(m_flats, [&](Flat& f) { return f.is->retainCount() == 1 && m_known.erase(f.is.data()); });
            for (auto& f : m_flats) flat(f);
            for (auto& t : m_tabs) tab(t);
        }
        for (auto& c : m_cards) card(c);
        bar();
        if (m_track) {
            slider(0);
            auto thumb = m_ui->m_positionSlider->getThumb();
            m_knob->setPosition(m_ui->m_positionSlider->convertToNodeSpace(thumb->getParent()->convertToWorldSpace(thumb->getPosition())));
            if (auto l = typeinfo_cast<CCLabelBMFont*>(m_ui->m_positionSlider->getChildByID("percentage"_spr)); l && std::string_view(l->getFntFile()) == "bigFont.fnt") l->setFntFile("studio-bold.fnt"_spr), l->setScale(.8f);
        }
    }

    // == single buttons

    static ccColor3B tint(int i) { return i == 1 ? mix(kAccent, kStrong, .25f) : i == 2 ? mix(kSoft, kStrong, .25f) : kText; }
    void face(Face& f, bool hovered) {
        if (!f.item->getParent()) return;
        auto sprite = typeinfo_cast<CCMenuItemSprite*>(f.item.data());
        if (auto picture = sprite ? sprite->getNormalImage() : nullptr; picture && picture->isVisible()) picture->setVisible(false);
        if (!f.item->isVisible()) return;
        std::string_view const id = f.is->id, where = f.is->menu;
        bool can = true, on = false;
        if (auto c = typeinfo_cast<CCRGBAProtocol*>(f.item.data())) can = c->getOpacity() > 190 && c->getColor().r > 190;
        auto picture = f.is->icon;
        if (where == "toolbar-categories-menu") on = m_ui->m_selectedMode == (id == "build-button" ? 2 : id == "edit-button" ? 3 : id == "delete-button" ? 1 : 4), can = true;
        if (f.toggle) if (auto back = backOf(f.toggle)) on = std::ranges::contains(m_lit, textureOf(back)), can = true;
        if (id == "music-playback-button" && m_ui->m_isPlayingMusic) picture = "stop";
        if (id == "playtest-button" && m_ui->m_editorLayer->m_playbackMode == PlaybackMode::Playing) picture = "pause";
        int const state = can | on << 1 | hovered << 2 | (picture != f.is->icon) << 3;
        if (std::exchange(f.state, state) == state) return;
        f.node->removeAllChildren();
        auto const size = f.item->getContentSize();
        f.node->setPosition(size / 2);
        bool const named = m_names && *f.is->name;
        float const side = std::min(size.width, size.height);
        auto put = [&](CCNode* n, CCPoint at) { n->setPosition(at), f.node->addChild(n); };
        bool const mode = where == "toolbar-categories-menu" || f.toggle;
        if (on) put(rounded(size - CCSize{2, 2}, kAccent, 6), {0, 0});
        else if (hovered && can) put(rounded(size - CCSize{1, 1}, kButton, 6), {0, 0});
        else if (mode) put(rounded(size - CCSize{2, 2}, kDark, 6), {0, 0});
        put(icon(picture, side * (named ? .46f : where == "layer-menu" ? .62f : .6f), on ? kOn : can ? tint(f.is->tint) : kOff), {0, named ? 5.f : 0.f});
        if (named) put(look::text(f.is->name, mode ? 7.2f : 6.2f, on ? kOn : can ? kText : kOff, true, size.width - 1), {0, -size.height / 2 + (mode ? 8.5f : 6.f)});
    }

    // == all others: only what is behind the picture changes

    void search(CCNode* n) {
        if (!n->isVisible() || n == this) return;
        if (auto b = typeinfo_cast<ButtonSprite*>(n)) {
            if (m_known.contains(b)) return;
            CCNode* back = backOf(b);
            if (!back || !back->isVisible()) return;
            m_known.insert(b);
            auto const size = back->getScaledContentSize();
            auto node = rounded(size, kButton, std::min(size.width, size.height) * .16f);
            node->setPosition(back->getPosition()), node->setAnchorPoint(back->getAnchorPoint()), b->addChild(node, -1);
            m_flats.push_back({b, back, node, typeinfo_cast<CreateMenuItem*>(b->getParent()) != nullptr});
            if (auto l = b->m_label; l && *l->getString() && std::string_view(l->getFntFile()) == "bigFont.fnt") {
                auto& f = m_flats.back();
                f.label = l, f.scale = l->getScale();
                l->setFntFile("studio-bold.fnt"_spr), l->setScale(std::min({.95f, (size.width - 5) / std::max(1.f, l->getContentWidth()), f.scale * 2.6f}));
            }
            return;
        }
        if (typeinfo_cast<GameObject*>(n) || typeinfo_cast<NineSlice*>(n) || typeinfo_cast<CCSpriteBatchNode*>(n) || typeinfo_cast<Label*>(n) || typeinfo_cast<look::Panel*>(n)) return;
        if (auto s = typeinfo_cast<CCSprite*>(n); s && !m_known.contains(s)) for (bool on : {true, false}) {
            auto f = CCSpriteFrameCache::get()->spriteFrameByName(on ? "GJ_tabOn_001.png" : "GJ_tabOff_001.png");
            if (!f || f->getTexture() != s->getTexture() || !f->getRect().equals(s->getTextureRect())) continue;
            m_known.insert(s);
            auto const size = s->getContentSize();
            auto node = rounded({size.width, size.height - 1}, kCard, 4);
            node->setPosition(size / 2), s->addChild(node, -1);
            m_tabs.push_back({s, node, s->getOpacity(), on ? Tab::On : Tab::Off});
        }
        if (auto s = typeinfo_cast<CCSprite*>(n); s && !m_known.contains(s)) {
            bool const round = typeinfo_cast<CircleButtonSprite*>(n), arrow = std::ranges::any_of(std::array{"GJ_arrow_01_001.png", "GJ_arrow_02_001.png"}, [&](auto name) {
                auto f = CCSpriteFrameCache::get()->spriteFrameByName(name);
                return f && f->getTexture() == s->getTexture() && f->getRect().equals(s->getTextureRect());
            });
            if (round || arrow) {
                m_known.insert(s);
                auto const size = s->getContentSize();
                CCNode* node = round ? static_cast<CCNode*>(rounded(size - CCSize{4, 4}, kAccent, size.width / 2)) : icon(s->isFlipX() ? "right" : "left", size.height, kText);
                node->setPosition(size / 2), s->addChild(node, -1);
                m_tabs.push_back({s, node, s->getOpacity(), round ? Tab::Round : Tab::Art});
                s->setCascadeOpacityEnabled(false);
            }
        }
        for (auto c : CCArrayExt<CCNode*>(n->getChildren())) search(c);
    }
    static CCTexture2D* textureOf(CCNode* back) {
        if (auto s = typeinfo_cast<CCSprite*>(back)) return s->getTexture();
        auto batch = back->getChildByType<CCSpriteBatchNode>(0);
        return batch ? batch->getTexture() : nullptr;
    }
    static CCNode* backOf(ButtonSprite* b) { return b->m_bgSprite ? static_cast<CCNode*>(b->m_bgSprite) : b->m_subBGSprite; }
    void flat(Flat& f) {
        if (auto now = backOf(f.is); now && now != f.back) f.back = now;
        if (f.back->isVisible()) f.back->setVisible(false);
        auto c = typeinfo_cast<CCRGBAProtocol*>(f.back.data());
        bool const dark = c && c->getColor().r < 200, on = f.object ? dark : std::ranges::contains(m_lit, textureOf(f.back));
        if (f.label) if (auto const c = on ? kOn : dark ? kOff : kText; !(f.label->getColor() == c)) f.label->setColor(c);
        // some are colored again with all that is in them, so it is looked at every time
        auto const shade = on ? kAccent : f.object ? mix(kCard, kButton, .55f) : kButton;
        GLubyte const solid = dark && !on ? 120 : 255;
        if (!(f.node->getColor() == shade)) f.node->setColor(shade);
        if (f.node->getOpacity() != solid) f.node->setOpacity(solid);
    }
    void tab(Tab& t) {
        t.is->setOpacity(0);
        if (std::exchange(t.seen, revision) == revision) return;
        bool const light = kCard.r > 128; // the pictures of the game on them are white
        auto c = typeinfo_cast<CCRGBAProtocol*>(t.node);
        c->setColor(t.kind == Tab::Off ? light ? ccColor3B{112, 106, 132} : kCard : t.kind == Tab::Art ? kText : kAccent), c->setOpacity(t.kind == Tab::Off ? 220 : 255);
    }

    // == what is behind them

    void card(Card& c) {
        std::optional<CCRect> r;
        for (auto id : c.menus) {
            auto m = menu(id);
            if (!m || !m->isVisible()) continue;
            for (auto i : CCArrayExt<CCNode*>(m->getChildren())) {
                if (!i->isVisible()) continue;
                auto const b = onScreen(i);
                if (b.size.width < 2) continue;
                if (!r) { r = b; continue; }
                CCPoint const lo{std::min(r->getMinX(), b.getMinX()), std::min(r->getMinY(), b.getMinY())};
                r = CCRect{lo.x, lo.y, std::max(r->getMaxX(), b.getMaxX()) - lo.x, std::max(r->getMaxY(), b.getMaxY()) - lo.y};
            }
        }
        if (!r) { if (c.node) c.node->setVisible(false); return; }
        if (c.side) { // all at the same distance from the edge
            float const by = c.side < 0 ? 5.5f - r->getMinX() : CCDirector::get()->getWinSize().width - 5.5f - r->getMaxX();
            if (std::abs(by) > .05f) for (auto id : c.menus) if (auto m = menu(id)) m->setPositionX(m->getPositionX() + by);
            r->origin.x += by;
        }
        CCRect const at{r->origin.x - 2.5f, r->origin.y - 2.5f, r->size.width + 5, r->size.height + 5};
        if (c.node && std::abs(c.at.size.width - at.size.width) < .1f && std::abs(c.at.size.height - at.size.height) < .1f) {
            c.node->setVisible(true);
            if (!c.at.equals(at)) c.at = at, c.node->setPosition({at.getMidX(), at.getMidY()});
            return;
        }
        if (c.node) c.node->removeFromParent();
        c.at = at, c.node = CCNode::create();
        auto const alpha = static_cast<GLubyte>(glass * 255);
        for (auto [n, y] : {std::pair<CCNode*, float>{shadow(at.size, static_cast<GLubyte>(90 * glass)), -1.5f}, {rounded(at.size + CCSize{1, 1}, kLine, 7.5f, alpha / 2), 0}, {rounded(at.size, kCard, 7, alpha), 0}}) n->setPosition({0, y}), c.node->addChild(n);
        c.node->setPosition({at.getMidX(), at.getMidY()}), c.node->setID("card"_spr);
        m_ui->addChild(c.node, 1);
    }
    void bar() {
        auto back = typeinfo_cast<CCSprite*>(menu("background-sprite"));
        if (!back || Mod::get()->getSettingValue<bool>("CustomToolbarBackground-enabled")) { if (m_bar) m_bar->setVisible(false); return; }
        back->setOpacity(0);
        auto const r = onScreen(back);
        if (!m_bar || std::abs(m_bar->getContentHeight() - r.getMaxY()) > .1f) {
            if (m_bar) m_bar->removeFromParent();
            auto const win = CCDirector::get()->getWinSize();
            CCSize const size{win.width + 20, r.getMaxY() + 20};
            m_bar = CCNode::create();
            m_bar->setContentSize({win.width, r.getMaxY()}), m_bar->setID("bar"_spr);
            auto const alpha = static_cast<GLubyte>(glass * 255);
            for (auto [n, y] : {std::pair<CCNode*, float>{shadow(size, static_cast<GLubyte>(110 * glass)), .5f}, {rounded(size, kLine, 3), .5f}, {rounded(size, kCard, 3, alpha), 0}}) n->setPosition({win.width / 2, r.getMaxY() - size.height / 2 + y}), m_bar->addChild(n);
            m_ui->addChild(m_bar, 1);
        }
        m_bar->setVisible(back->isVisible());
    }

    // == the mouse

    void hideTip() { if (m_tip) m_tip->removeFromParent(), m_tip = nullptr; m_hover = -1; }
    void hover(float dt) {
        auto const at = mouse();
        int found = -1;
        bool const covered = look::Panel::over(at) || m_ui->m_isPaused || CCScene::get()->getChildByType<FLAlertLayer>(0);
        if (!covered) for (size_t i = 0; i < m_faces.size() && found < 0; i++) {
            auto const& f = m_faces[i];
            if (f.item->getParent() && f.item->isVisible() && f.item->getParent()->isVisible() && onScreen(f.item).containsPoint(at)) found = static_cast<int>(i);
        }
        if (found != m_hover) hideTip(), m_hover = found, m_hoverTime = 0;
        if (found < 0 || m_tip || (m_hoverTime += dt) < .45f) return;
        auto const r = onScreen(m_faces[found].item);
        bool const side = std::string_view(m_faces[found].is->menu) != "undo-menu" && std::string_view(m_faces[found].is->menu) != "settings-menu";
        m_ui->addChild(m_tip = tip(m_faces[found].is->tip, r, side), 2000);
    }
};

struct $modify(EditorUI) {
    static void onModify(auto& self) { (void)self.setHookPriorityAfterPost("EditorUI::init", "geode.node-ids"); }
    bool init(LevelEditorLayer* editor) {
        if (!EditorUI::init(editor)) return false;
        addChild(Clean::create(this)); // it starts with the first frame, when all others are done
        return true;
    }
};

} // namespace editor
