// Type what you want to do. Finds the buttons of the editor, everything that can have a key, settings and saved structures
#include "pages.hpp"
#include <editor/buttons.hpp>
#include <look/panel.hpp>
#include <structures/structures.hpp>
#include <Geode/loader/SettingV3.hpp>

using namespace geode::prelude;

namespace pages {

using namespace look;

struct Action { std::string name, icon, kind, key; std::function<void()> run; };

static std::vector<Action> actions() {
    std::vector<Action> all;
    auto ui = EditorUI::get();
    for (auto& k : editor::kKnown) {
        auto item = ui ? editor::find(ui, k) : nullptr;
        if (!item || !item->isVisible() || std::string_view(k.id) == "8ro.geostudio/search-open") continue;
        std::string name = std::string(k.tip).substr(0, std::string_view(k.tip).find('\n')), key;
        if (auto const at = name.find(" ("); at != std::string::npos) key = name.substr(at + 2, name.size() - at - 3), name.resize(at);
        all.push_back({name, k.icon, "Button", key, [item = Ref(item)] { if (item->getParent()) item->activate(); }});
    }
    std::string group;
    for (auto const& id : Mod::get()->getSettingKeys()) {
        auto const is = Mod::get()->getSetting(id);
        if (!is) continue;
        auto name = is->getDisplayName();
        if (cast::typeinfo_pointer_cast<TitleSettingV3>(is)) group = name;
        else if (auto k = cast::typeinfo_pointer_cast<KeybindSettingV3>(is)) {
            if (id == "keybind-search" || id.contains("modifier") || std::ranges::any_of(all, [&](auto& a) { return a.name == name; })) continue;
            auto const keys = k->getValue();
            all.push_back({name, "keyboard", "Tool", keys.empty() ? "" : keys[0].toString(), [id, keys] { KeybindSettingPressedEventV3(Mod::get(), id).send(keys.empty() ? Keybind() : keys[0], true, false, 0.); }});
        }
        else if (auto b = cast::typeinfo_pointer_cast<BoolSettingV3>(is)) {
            bool const on = b->getValue();
            all.push_back({name == "Enabled" ? group : name, "gear", on ? "On, turn it off" : "Off, turn it on", "", [b, on] { b->setValue(!on); }});
        }
    }
    for (auto page : {"Look", "Structures", "Studio", "Editor", "Objects", "Grid", "Triggers", "Popups", "Saving", "Keys"}) all.push_back({std::string(page) + " settings", "gear", "Page", "", [page] { settings(page); }});
    for (auto& [name, text] : structures::saved()) all.push_back({name, "structures", "Structure", "", [text] { structures::stamp(text); }});
    return all;
}
// how well it fits, 0 is not at all: the start of the name, then of a word, then anywhere
static int fits(std::string name, std::string what) {
    for (auto s : {&name, &what}) for (auto& c : *s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    if (what.empty()) return 1;
    if (name.starts_with(what)) return 4;
    if (name.contains(" " + what)) return 3;
    if (name.contains(what)) return 2;
    for (size_t at = 0, k = 0; k < what.size(); k++) { // every word of it in any order
        if (what[k] != ' ' && k + 1 < what.size()) continue;
        auto const word = what.substr(at, k + (what[k] != ' ') - at);
        if (!name.contains(word)) return 0;
        at = k + 1;
    }
    return 1;
}

class Search : public Panel {
    static constexpr float kWide = 270, kRow = 19;
    static constexpr int kRows = 9;
    std::vector<Action> m_all;
    std::vector<int> m_found;
    std::string m_query;
    int m_at = 0, m_from = 0;

public:
    static Search* create() {
        auto p = new Search();
        auto const win = CCDirector::get()->getWinSize();
        p->m_all = actions(), p->look();
        p->setup("search"_spr, {kWide, 40 + kRows * kRow}, win / 2, {.5f, .5f}, true);
        p->autorelease();
        return p;
    }

private:
    void look() {
        m_found.clear(), m_at = m_from = 0;
        for (int i = 0; i < static_cast<int>(m_all.size()); i++) if (fits(m_all[i].name, m_query)) m_found.push_back(i);
        std::ranges::stable_sort(m_found, std::greater{}, [&](int i) { return fits(m_all[i].name, m_query) * 2 + (m_all[i].icon != "gear" || m_all[i].kind == "Page"); }); // switches last
    }
    void step(int by) { // and it stays in sight
        m_at = std::clamp(m_at + by, 0, std::max(0, static_cast<int>(m_found.size()) - 1));
        m_from = std::clamp(m_from, std::max(0, m_at - kRows + 1), m_at);
        m_dirty = true;
    }
    void wheel(float by) override { m_from = std::clamp(m_from + static_cast<int>(by), 0, std::max(0, static_cast<int>(m_found.size()) - kRows)), m_dirty = true; }
    void go(int at) {
        if (at >= static_cast<int>(m_found.size())) return;
        close();
        queueInMainThread([f = m_all[m_found[at]].run] { f(); }); // when this one is gone
    }
    bool key(enumKeyCodes k, KeyboardModifier) override {
        if (k == KEY_Down || k == KEY_ArrowDown) return step(1), true;
        if (k == KEY_Up || k == KEY_ArrowUp) return step(-1), true;
        if (k == KEY_Enter || k == KEY_NumEnter) return go(m_at), true;
        return false;
    }
    void build() override {
        m_y = m_size.height - 18;
        put(icon("search", 11, kAccent), {17, m_y});
        auto in = field(m_query, "What do you want to do?", 28, kWide - 38, [this](std::string const& s) { m_query = s, look(), m_dirty = true; });
        in->focus();
        float const top = m_size.height - 33;
        for (int k = 0; k < kRows && m_from + k < static_cast<int>(m_found.size()); k++) {
            auto const& a = m_all[m_found[m_from + k]];
            bool const on = m_from + k == m_at;
            auto node = CCNode::create();
            node->setContentSize({kWide - 16, kRow - 1});
            auto add = [&](CCNode* n, CCPoint at, CCPoint anchor) { n->setAnchorPoint(anchor), n->setPosition(at), node->addChild(n); };
            float const mid = (kRow - 1) / 2, wide = kWide - 16;
            if (on) add(rounded({wide, kRow - 1}, kAccent, 4), {wide / 2, mid}, {.5f, .5f});
            add(icon(a.icon.c_str(), 9.5f, on ? kOn : kFaint), {12, mid}, {.5f, .5f});
            add(look::text(a.name, 6.8f, on ? kOn : kText, on, 140), {23, mid}, {0, .5f});
            float right = wide - 7;
            if (!a.key.empty() && a.key.size() < 16) { auto c = cap(a.key); right -= c->getContentWidth(), add(c, {right, mid}, {0, 0}), right -= 6; }
            add(look::text(a.kind, 5.6f, on ? kOn : kFaint, false, 60), {right, mid}, {1, .5f});
            item(node, fmt::format("found {}", k), {kWide / 2, top - kRow * (k + .5f)}, [this, at = m_from + k] { go(at); }, 1.02f);
        }
        if (m_found.empty()) m_y = top - 20, align(text("Nothing has that name", kWide / 2, kFaint, 200), .5f);
        if (m_found.size() > kRows) {
            float const room = kRows * kRow, part = static_cast<float>(kRows) / m_found.size();
            put(rounded({2, std::max(8.f, room * part)}, kOff, 1), {kWide - 4, top - room * (static_cast<float>(m_from) / m_found.size() + part / 2)});
        }
    }
};

void search() {
    for (auto p : Panel::all) if (p->getID() == "search"_spr) return p->close();
    if (EditorUI::get()) CCScene::get()->addChild(Search::create(), CCScene::get()->getHighestChildZ() + 1);
}

} // namespace pages
