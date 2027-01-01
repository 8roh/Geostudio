// The settings page: the themes, and every setting of the mod sorted into pages. A new setting shows up by itself
#include "pages.hpp"
#include <look/panel.hpp>
#include <Geode/loader/SettingV3.hpp>
#include <Geode/modify/EditorUI.hpp>
#include <Geode/ui/ColorPickPopup.hpp>
#include <Geode/utils/cocos.hpp>

using namespace geode::prelude;

namespace pages {

using namespace look;

struct Page { char const *name, *icon, *help; std::vector<std::string_view> groups; };
static std::vector<Page> const& pagesAll() {
    static std::vector<Page> const list{
        {"Look", "palette", "", {"look-section", "UIScaling-title", "CustomToolbarBackground-title"}},
        {"Structures", "structures", "", {"structures-section", "ThatPasteButton-title"}},
        {"Studio", "studio", "", {"studio-section", "gaps-section"}},
        {"Editor", "build", "", {"redesigned-uis-section", "interface-title", "scrolling-title", "CanvasRotate-title", "ImprovedControls-title", "RotationControl-title", "EditTools-title", "ScrollableObjects-title", "RepeatingEditorButtons-title"}},
        {"Objects", "objects", "", {"objects-title", "ObjectAlignment-title", "ObjectSearch-title", "ObjectTooltips-title", "PlacePreview-title", "BetterSelect-title", "SingleDeselect-title", "AutoBuildHelper-title"}},
        {"Grid", "grid", "", {"EditorGridCustomization-title", "AdvancedGridControls-title"}},
        {"Triggers", "trigger", "", {"trigger-indicator-section", "StartPosSwitcher-title"}},
        {"Popups", "groups", "", {"ImprovedColorPicker-title", "ImprovedGroupView-title", "QuickExtras-title", "NegateInput-title", "AwesomeModifierIcons-title", "hIDe-title"}},
        {"Saving", "save", "", {"level-section", "meta-section"}},
        {"Keys", "keyboard", "", {}}, // all keys of all groups
        {"More", "gear", "", {}}, // what is nowhere else
    };
    return list;
}

struct Entry { std::string key, group, name, help; std::shared_ptr<SettingV3> is; };
struct Group { std::string key, name, help; std::vector<Entry> in; };
static std::string plain(std::string const& s) { // without <cy>colors</c>
    std::string out;
    for (size_t i = 0; i < s.size(); i++) {
        if (s[i] == '<') if (auto const end = s.find('>', i); end != std::string::npos && end - i < 6) { i = end; continue; }
        out += s[i] == '\n' ? ' ' : s[i];
    }
    return out;
}
static std::string shortly(std::string s, size_t most) { // whole sentences when they fit
    if (s.size() <= most) return s;
    if (auto const end = s.rfind(". ", most); end != std::string::npos && end > 20) return s.substr(0, end + 1);
    return s.substr(0, s.rfind(' ', most - 1)) + "…";
}
static std::vector<Group> const& groups() {
    static std::vector<Group> const list = [] {
        std::vector<Group> out;
        for (auto const& key : Mod::get()->getSettingKeys()) {
            auto is = Mod::get()->getSetting(key);
            if (!is) continue;
            if (cast::typeinfo_pointer_cast<TitleSettingV3>(is)) { out.push_back({key, is->getDisplayName()}); continue; }
            if (out.empty()) out.push_back({"", "Geostudio"});
            auto help = plain(is->getDescription().value_or(""));
            if (cast::typeinfo_pointer_cast<InfoSettingV3>(is)) { out.back().help = help; continue; }
            auto name = is->getDisplayName();
            out.back().in.push_back({key, out.back().name, name == "Enabled" ? out.back().name : name, help, is});
        }
        return out;
    }();
    return list;
}
static bool isKey(Entry const& e) { return cast::typeinfo_pointer_cast<KeybindSettingV3>(e.is) != nullptr; }
static bool has(std::string const& in, std::string const& what) {
    return std::search(in.begin(), in.end(), what.begin(), what.end(), [](unsigned char a, unsigned char b) { return std::tolower(a) == std::tolower(b); }) != in.end();
}

class Settings : public Panel {
    static constexpr float kWide = 430, kHigh = 262, kSide = 92, kIn = kSide + 14, kRow = kWide - kIn - 16; // the list on the left, then the rows
    static inline int s_page = 0;
    struct Row { float height; std::function<void()> make; }; // m_y is its middle then
    int m_from = 0; // the first row that shows
    std::string m_query;
    std::string m_asks; // the key setting that waits for its key
    bool m_focus = false;

public:
    static Settings* create(std::string const& page) {
        for (size_t i = 0; i < pagesAll().size(); i++) if (pagesAll()[i].name == page) s_page = static_cast<int>(i);
        auto p = new Settings();
        auto const win = CCDirector::get()->getWinSize();
        p->setup("settings"_spr, {std::min(kWide, win.width - 8), kHigh}, win / 2, {.5f, .5f}, true);
        p->autorelease();
        return p;
    }

private:
    void wheel(float by) override { m_from += static_cast<int>(by), m_dirty = true; }
    bool key(enumKeyCodes k, KeyboardModifier mods) override {
        if (m_asks.empty()) return false;
        static constexpr enumKeyCodes alone[] = {KEY_LeftShift, KEY_RightShift, KEY_Shift, KEY_Control, KEY_LeftControl, KEY_RightContol, KEY_Alt};
        if (std::ranges::contains(alone, k)) return true; // and now the other one
        if (auto is = cast::typeinfo_pointer_cast<KeybindSettingV3>(Mod::get()->getSetting(m_asks)); is && k != KEY_Escape) is->setValue(k == KEY_Backspace ? std::vector<Keybind>{} : std::vector{Keybind(k, mods)});
        m_asks.clear(), m_dirty = true;
        return true;
    }

    float wide() const { return m_size.width - kIn - 16; }
    void build() override {
        title("Settings", icon("gear", 13, kAccent));
        m_y -= 21;
        put(icon("search", 8, kFaint), {16, m_y});
        auto in = field(m_query, "Search", 23, kSide - 19, [this](std::string const& s) { m_query = s, m_from = 0, m_focus = m_dirty = true; });
        if (std::exchange(m_focus, false)) in->focus();
        m_y -= 20;
        for (int i = 0; i < static_cast<int>(pagesAll().size()); i++, m_y -= 17) {
            bool const on = i == s_page && m_query.empty();
            auto node = CCNode::create();
            node->setContentSize({kSide - 8, 16});
            if (on) node->addChildAtPosition(rounded({kSide - 8, 16}, kAccent, 4), Anchor::Center, {0, 0}, false);
            node->addChildAtPosition(icon(pagesAll()[i].icon, 9.5f, on ? kOn : kFaint), Anchor::Left, {11, 0}, false);
            auto l = look::text(pagesAll()[i].name, 6.6f, on ? kOn : kText, on);
            l->setAnchorPoint({0, .5f}), node->addChildAtPosition(l, Anchor::Left, {21, 0}, false);
            item(node, std::string("page ") + pagesAll()[i].name, {8 + (kSide - 8) / 2, m_y}, [this, i] { s_page = i, m_from = 0, m_query.clear(), m_asks.clear(); }, 1.03f);
        }
        put(rounded({.5f, m_size.height - 32}, kLine, .2f), {kSide + 7, (m_size.height - 32) / 2 + 6});

        auto const rows = list();
        float const top = m_size.height - 27, room = top - 8;
        // as far down as it goes: the last rows fill the page
        int last = static_cast<int>(rows.size());
        for (float h = 0; last > 0 && (h += rows[last - 1].height) <= room;) last--;
        m_from = std::clamp(m_from, 0, last);
        float y = top;
        size_t i = m_from;
        for (; i < rows.size() && y - rows[i].height >= 8 - .01f; i++) m_y = y - rows[i].height / 2, rows[i].make(), y -= rows[i].height;
        if (last > 0) {
            float const part = std::max(.08f, static_cast<float>(i - m_from) / rows.size()), at = (1 - part) * m_from / last;
            put(rounded({2.5f, room}, kDark, 1.2f), {m_size.width - 7, 8 + room / 2});
            put(rounded({2.5f, room * part}, kOff, 1.2f), {m_size.width - 7, top - room * (at + part / 2)});
            m_holds.push_back({{m_size.width - 12, 8, 11, room}, [this, room, last](CCPoint at) { m_from = static_cast<int>(std::lround((1 - at.y / room) * last)), m_dirty = true; }});
        }
        if (rows.empty()) m_y = top - 20, text("Nothing has that name", kIn, kFaint, wide());
    }

    std::vector<Row> list() {
        std::vector<Row> rows;
        auto head = [&](std::string const& name, std::string const& help) {
            rows.push_back({rows.empty() ? 16.f : 22.f, [this, name] { m_y -= 1, text(name, kIn, kStrong, wide(), 7.4f, true); }});
            if (!help.empty()) rows.push_back({10, [this, help] { text(shortly(help, 110), kIn, kFaint, wide(), 5.6f); }});
        };
        auto add = [&](Entry const& e) { rows.push_back({e.help.empty() ? 19.f : 25.f, [this, &e] { entry(e); }}); };
        if (!m_query.empty()) {
            for (auto& g : groups()) {
                bool first = true;
                for (auto& e : g.in) if (has(e.name, m_query) || has(g.name, m_query) || (m_query.size() > 2 && has(e.help, m_query))) { if (std::exchange(first, false)) head(g.name, ""); add(e); }
            }
            return rows;
        }
        auto const& page = pagesAll()[s_page];
        std::string_view const name = page.name;
        if (name == "Look") themes(rows, head);
        if (name == "Keys") {
            for (auto& g : groups()) {
                bool first = true;
                for (auto& e : g.in) if (isKey(e)) { if (std::exchange(first, false)) head(g.key == "keybinds-section" ? "Editor" : g.name, ""); add(e); }
            }
            return rows;
        }
        auto show = [&](Group const& g) {
            if (std::ranges::all_of(g.in, [](auto& e) { return isKey(e) || e.key == "look-base" || e.key == "look-accent"; })) return;
            head(g.name, g.help);
            for (auto& e : g.in) if (e.key != "look-base" && e.key != "look-accent" && (!isKey(e) || name == "Structures")) add(e);
        };
        if (name == "More") { for (auto& g : groups()) if (std::ranges::none_of(pagesAll(), [&](auto& p) { return std::ranges::contains(p.groups, g.key); })) show(g); }
        else for (auto key : page.groups) for (auto& g : groups()) if (g.key == key) show(g);
        return rows;
    }

    void themes(std::vector<Row>& rows, auto const& head) {
        head("Theme", "");
        rows.push_back({50, [this] {
            auto const now = Mod::get()->getSettingValue<std::string>("look-base");
            float const each = (wide() - 5 * 5) / 6;
            for (int i = 0; i < static_cast<int>(bases().size()); i++) { // small ones of the Studio
                auto const& b = bases()[i];
                auto node = CCNode::create();
                node->setContentSize({each, 44});
                auto part = [&](float x, float y, float w, float h, ccColor3B c, float corner = 1.5f) { auto r = rounded({w, h}, c, corner); r->setPosition({x + w / 2, y + h / 2}), node->addChild(r); };
                if (b.name == now) part(-1.5f, 10.5f, each + 3, 35, kAccent, 5);
                part(0, 12, each, 32, b.field, 4), part(2.5f, 36, each - 5, 5.5f, b.card), part(2.5f, 15, 7, 19, b.card), part(each - 16.5f, 15, 14, 19, b.card);
                part(4, 29.5f, 4, 3, kAccent, 1), part(4, 25, 4, 3, b.button, 1), part(4, 20.5f, 4, 3, b.button, 1), part(each - 14.5f, 29, 10, 3, kSoft, 1), part(each - 14.5f, 24, 10, 3, b.button, 1), part(each - 14.5f, 19, 7, 2, b.faint, 1);
                auto l = look::text(b.name, 5.8f, b.name == now ? kStrong : kFaint, b.name == now, each);
                l->setPosition({each / 2, 5}), node->addChild(l);
                item(node, "theme " + b.name, {kIn + (each + 5) * i + each / 2, m_y}, [name = b.name] { Mod::get()->setSettingValue("look-base", name); }, 1.04f);
            }
        }});
        head("Color", "");
        rows.push_back({24, [this] {
            float x = kIn + 9;
            bool own = true;
            auto dot = [&](std::string const& id, ccColor3B a, ccColor3B b, bool on, std::function<void()> f) {
                auto node = CCNode::create();
                node->setContentSize({18, 18});
                if (on) node->addChildAtPosition(rounded({19, 19}, kStrong, 9.5f), Anchor::Center, {0, 0}, false), node->addChildAtPosition(rounded({17, 17}, kCard, 8.5f), Anchor::Center, {0, 0}, false);
                node->addChildAtPosition(rounded({14.5f, 14.5f}, a, 7.2f), Anchor::Center, {0, 0}, false);
                node->addChildAtPosition(rounded({5.5f, 5.5f}, b, 2.7f), Anchor::Center, {3, -3}, false);
                item(node, id, {x, m_y}, std::move(f), 1.12f), x += 22;
            };
            for (auto& a : accents()) { bool const on = a.color == kAccent; own &= !on; dot("color " + a.name, a.color, a.soft, on, [c = a.color] { Mod::get()->setSettingValue("look-accent", c); }); }
            text("Your own", x, kFaint, 40, 5.8f);
            field(cc3bToHexString(kAccent), "Hex", x + 33, wide() + kIn - x - 33 - 22, [](std::string const& s) { if (auto c = cc3bFromHexString(s)) Mod::get()->setSettingValue("look-accent", c.unwrap()); });
            x = kIn + wide() - 9;
            dot("color own", kAccent, kSoft, own, [] { pick(kAccent, [](ccColor4B c) { Mod::get()->setSettingValue("look-accent", to3B(c)); }); });
        }});
    }
    static void pick(auto const& now, std::function<void(ccColor4B)> f) {
        auto p = ColorPickPopup::create(now);
        p->setCallback([f](ccColor4B const& c) { f(c); });
        p->show();
        handleTouchPriorityWith(p, -900, true); // it is above the page
    }

    // one setting: its name on the left, what changes it on the right
    void entry(Entry const& e) {
        bool const can = e.is->shouldEnable();
        float const x = kIn, right = kIn + wide(), control = 96, words = wide() - control - 10, mid = m_y;
        put(rounded({wide(), .4f}, kLine, .2f, 110), {x + wide() / 2, mid - (e.help.empty() ? 9.5f : 12.5f)});
        if (!e.help.empty()) {
            m_y = mid + 4.5f;
            auto h = put(look::text(shortly(e.help, 84), 5.2f, can ? kFaint : kOff, false, words), {x, mid - 5});
            h->setAnchorPoint({0, .5f});
        }
        text(e.name, x, can ? kText : kOff, words, 6.4f);
        m_y = mid;
        auto set = [&]<class T>(std::shared_ptr<T> is) { return [is, can](auto v) { if (can) is->setValue(v); }; };
        if (auto b = cast::typeinfo_pointer_cast<BoolSettingV3>(e.is)) toggle(e.key, b->getValue(), right, set(b), can);
        else if (auto n = cast::typeinfo_pointer_cast<IntSettingV3>(e.is)) number(n, right - control, control, can);
        else if (auto n = cast::typeinfo_pointer_cast<FloatSettingV3>(e.is)) number(n, right - control, control, can);
        else if (auto s = cast::typeinfo_pointer_cast<StringSettingV3>(e.is)) {
            auto const options = s->getEnumOptions().value_or(std::vector<std::string>{});
            int const now = static_cast<int>(std::ranges::find(options, std::string(s->getValue())) - options.begin());
            if (options.empty()) field(std::string(s->getValue()), e.name, right - control, control, set(s));
            else choices(options, now, right - control - (options.size() > 2 ? 30 : 0), control + (options.size() > 2 ? 30 : 0), [=](int i) { if (can) s->setValue(options[i]); });
        }
        else if (auto c = cast::typeinfo_pointer_cast<Color3BSettingV3>(e.is)) swatch(e.key, right, c->getValue(), 255, [c] { pick(c->getValue(), [c](ccColor4B v) { c->setValue(to3B(v)); }); });
        else if (auto c = cast::typeinfo_pointer_cast<Color4BSettingV3>(e.is)) swatch(e.key, right, to3B(c->getValue()), c->getValue().a, [c] { pick(c->getValue(), [c](ccColor4B v) { c->setValue(v); }); });
        else if (auto k = cast::typeinfo_pointer_cast<KeybindSettingV3>(e.is)) {
            bool const asks = m_asks == e.key;
            std::string keys;
            for (auto& b : k->getValue()) keys += (keys.empty() ? "" : " or ") + b.toString();
            button(asks ? "Press a key" : keys.empty() ? "None" : keys, right - 86, 86, [this, key = e.key, asks] { m_asks = asks ? "" : key; }, asks)->setID(e.key);
        }
        else button("Open", right - 50, 50, [] { openSettingsPopup(Mod::get(), false); });
        if (!e.is->isDefaultValue() && can) put(rounded({3, 3}, kAccent, 1.5f), {x - 5, e.help.empty() ? mid : mid + 4.5f}); // it was changed
    }
    void swatch(std::string const& id, float right, ccColor3B c, GLubyte alpha, std::function<void()> f) {
        auto node = CCNode::create();
        node->setContentSize({34, 13});
        for (auto [size, color, a] : {std::tuple{CCSize{35, 14}, kLine, GLubyte(255)}, {CCSize{34, 13}, kField, GLubyte(255)}, {CCSize{34, 13}, c, alpha}}) node->addChildAtPosition(rounded(size, color, 3, a), Anchor::Center, {0, 0}, false);
        item(node, id, {right - 17, m_y}, std::move(f));
    }
    template <class T> void number(std::shared_ptr<T> n, float x, float width, bool can) {
        using V = std::decay_t<decltype(n->getValue())>;
        constexpr bool whole = std::is_same_v<V, int64_t>;
        auto shown = [](V v) { if constexpr (whole) return fmt::format("{}", v); else { auto s = fmt::format("{:.3f}", v); while (s.ends_with('0')) s.pop_back(); if (s.ends_with('.')) s.pop_back(); return s; } };
        auto const lo = n->getMinValue(), hi = n->getMaxValue();
        if (lo && hi && *hi - *lo <= 200) { // further than that nobody hits it with a mouse
            double const low = static_cast<double>(*lo), span = static_cast<double>(*hi) - low, step = whole ? 1. : span > 20 ? 1. : span > 5 ? .1 : span > 1.01 ? .05 : .01;
            slider(x, width, static_cast<float>((n->getValue() - low) / span), shown(n->getValue()), [=](float t) { if (can) n->setValue(static_cast<V>(std::clamp(std::round((low + t * span) / step) * step, low, low + span))); });
            return;
        }
        auto in = field(shown(n->getValue()), "0", x + width - 56, 56, [=](std::string const& s) { if (auto v = numFromString<V>(s); v && can) n->setValue(std::clamp(v.unwrap(), lo.value_or(std::numeric_limits<V>::lowest()), hi.value_or(std::numeric_limits<V>::max()))); });
        in->setCommonFilter(whole ? CommonFilter::Int : CommonFilter::Float);
    }
};

void settings(std::string const& page) {
    for (auto p : Panel::all) if (p->getID() == "settings"_spr) return p->close();
    CCScene::get()->addChild(Settings::create(page), CCScene::get()->getHighestChildZ() + 1);
}

struct $modify(EditorUI) {
    bool init(LevelEditorLayer* editor) {
        if (!EditorUI::init(editor)) return false;
        for (auto [key, f] : {std::pair<char const*, void (*)()>{"keybind-settings", [] { settings(); }}, {"keybind-search", [] { search(); }}})
            addEventListener(KeybindSettingPressedEventV3(Mod::get(), key), [f](Keybind const&, bool down, bool repeat, double) { if (down && !repeat) f(); });
        return true;
    }
};

} // namespace pages
