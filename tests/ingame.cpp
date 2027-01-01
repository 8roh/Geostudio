// In-game self test, only built with -DGEOSTUDIO_SELFTEST=ON. Start a copy of the game with --geode:8ro.geostudio.test=studio, pictures, rest, gaps, structures or look
// Results go to selftest.txt and *.png in the save folder of the mod.
#include <utils/Command.hpp>
#include "../src/gaps/limits.hpp"
#include "../src/gaps/compat.hpp"
#include "../src/studio/core.hpp"
#include "../src/utils/GMD.hpp"
#include "../src/features/backups/Backup.hpp"
#include <settings/SettingsPopup.hpp>
#include <look/look.hpp>
#include <structures/structures.hpp>
#include <structures/text.hpp>
#include <Geode/Geode.hpp>
#include <Geode/modify/CCEGLView.hpp>
#include <Geode/modify/EditorPauseLayer.hpp>
#include <Geode/modify/GameManager.hpp>
#include <Geode/modify/MenuLayer.hpp>
#include <alphalaneous.editortab_api/API.hpp>
#include <fstream>
using namespace geode::prelude;
namespace eut { std::string panelSaid(); void panelSet(Setup const&, double gap); }

static double now() { static auto const t0 = std::chrono::steady_clock::now(); return std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count(); }
static void report(std::string const& line) {
    log::info("selftest: {}", line);
    std::ofstream(genie::fromGeode(Mod::get()->getSaveDir()) / "selftest.txt", std::ios::app) << fmt::format("[{:.1f}s] {}\n", now(), line);
}
static int s_failed = 0;
static void finish(std::string const& what) { report(fmt::format("{}: {}", s_failed ? "FAIL" : "PASS", what)); TerminateProcess(GetCurrentProcess(), s_failed ? 1 : 0); /* 2.2091 crashes in _Exit */ }
static void check(bool ok, std::string const& what) { s_failed += !ok; report((ok ? "ok: " : "FAIL: ") + what); }
static void shot(std::string const& name) {
    auto size = CCDirector::get()->getWinSize();
    auto target = CCRenderTexture::create(static_cast<int>(size.width), static_cast<int>(size.height), kCCTexture2DPixelFormat_RGBA8888, GL_DEPTH24_STENCIL8);
    target->beginWithClear(.1f, .1f, .15f, 1);
    CCScene::get()->visit();
    target->end();
    auto image = target->newCCImage(true);
    image->saveToFile(genie::utf8(genie::fromGeode(Mod::get()->getSaveDir()) / (name + ".png")).c_str(), true);
    image->release();
}
static CCNode* byId(CCNode* in, std::string const& id) {
    if (in->getID() == id) return in;
    for (auto c : CCArrayExt<CCNode*>(in->getChildren())) if (auto n = byId(c, id)) return n;
    return nullptr;
}
static void click(std::string const& id) {
    auto item = typeinfo_cast<CCMenuItem*>(byId(CCScene::get(), id));
    check(item, "there is a button " + id);
    if (item) item->activate();
}
static int missing(CCNode* in) { // pictures that are the pink and black one instead
    auto s = typeinfo_cast<CCSprite*>(in);
    int n = s && s->isUsingFallback();
    for (auto c : CCArrayExt<CCNode*>(in->getChildren())) n += missing(c);
    return n;
}
static void pictures(std::string const& where, std::vector<std::string> const& ids = {"gap-tools"_spr, "gap-tools-open"_spr}) {
    int n = 0;
    for (auto const& id : ids) if (auto node = byId(CCScene::get(), id)) n += missing(node); else n++;
    check(!n, fmt::format("{} pictures are missing in {}", n, where));
}
static LevelEditorLayer* editor() { return LevelEditorLayer::get(); }
static void lookAt(CCPoint at) { // in the middle of the screen
    auto layer = editor()->m_objectLayer;
    layer->setPosition(CCDirector::get()->getWinSize() / 2 - at * layer->getScale());
}
static float freeRoom() { // of the two blocks that were placed
    float lo = 0, hi = 1e9f;
    for (auto o : CCArrayExt<GameObject*>(editor()->m_objects)) if (o->m_objectID == 1 && o->m_scaleX == 1) {
        auto const b = o->getObjectRect();
        o->getPositionY() < 300 ? lo = std::max(lo, b.getMaxY()) : hi = std::min(hi, b.getMinY());
    }
    return hi - lo;
}
struct Step { float wait; std::function<void()> run; std::function<bool()> until = {}; };
static std::vector<Step> s_steps;
class Runner : public CCObject {
    size_t m_at = 0;
    double m_next = 0;
    bool m_ready = false;
    void update(float) override {
        if (now() > 150) { s_failed++; finish("TIMEOUT"); }
        if (!m_ready) {
            m_ready = CCScene::get()->getChildByType<MenuLayer>(0) && now() > 2;
            if (m_ready) for (auto c : CCArrayExt<CCNode*>(CCScene::get()->getChildren())) if (typeinfo_cast<FLAlertLayer*>(c)) c->setVisible(false);
            return;
        }
        if (now() < m_next || m_at >= s_steps.size() || (s_steps[m_at].until && !s_steps[m_at].until())) return;
        s_steps[m_at].run();
        if (++m_at < s_steps.size()) m_next = now() + s_steps[m_at].wait;
    }
};

namespace studio { // only there in a test build
bool testClick(std::string const& id, CCPoint part);
void testDrag(std::vector<Vec> const& points);
Document& testDocument();
Canvas& testCanvas();
CCPoint testCorner();
bool testImport(std::filesystem::path const& p);
void testKey(enumKeyCodes key, bool ctrl);
size_t testPieces();
bool testOpen();
}
namespace studio { CCPoint testWhere(std::string const& id); void testMouse(std::optional<CCPoint> at); }
static void press(std::string const& id, CCPoint part = {.5f, .5f}) { check(studio::testClick(id, part), "the studio has " + id); }
static std::filesystem::path in(std::string const& name) { return genie::fromGeode(Mod::get()->getSaveDir()) / name; }
// how much of the picture looks like the canvas. `corner` and `scale` say where it is on the screen
static studio::Image s_canvas;
static void compare(std::string const& what, CCPoint corner, float unit, float need) {
    auto size = CCDirector::get()->getWinSize();
    auto target = CCRenderTexture::create(static_cast<int>(size.width), static_cast<int>(size.height));
    target->beginWithClear(0, 0, 0, 1);
    auto batch = editor()->m_objectLayer;
    batch->visit();
    target->end();
    auto image = target->newCCImage(false);
    int good = 0, all = 0, worst = 0;
    long long off = 0;
    float const px = static_cast<float>(image->getWidth()) / size.width;
    for (int y = 2; y < s_canvas.h; y += 3) for (int x = 2; x < s_canvas.w; x += 3) {
        auto const c = s_canvas.get(x, y);
        if (c.a < 255) continue;
        bool edge = false; // there the two never fit exactly
        for (int i = -2; i <= 2; i++) edge |= !(s_canvas.get(x + i, y) == c) || !(s_canvas.get(x, y + i) == c);
        if (edge) continue;
        auto const at = editor()->m_objectLayer->convertToWorldSpace(corner + CCPoint{(x + .5f) * unit, -(y + .5f) * unit});
        int const sx = static_cast<int>(at.x * px), sy = static_cast<int>(at.y * px);
        if (sx < 0 || sy < 0 || sx >= image->getWidth() || sy >= image->getHeight()) continue;
        auto p = image->getData() + (sy * image->getWidth() + sx) * 4;
        int const d = std::max({std::abs(p[0] - c.r), std::abs(p[1] - c.g), std::abs(p[2] - c.b)});
        if (all % 400 == 0) report(fmt::format("  canvas {},{} {:02x}{:02x}{:02x} screen {},{} {:02x}{:02x}{:02x}", x, y, c.r, c.g, c.b, sx, sy, p[0], p[1], p[2]));
        all++, good += d <= 10, off += d, worst = std::max(worst, d);
    }
    image->saveToFile(genie::utf8(in(what + " placed.png")).c_str(), true);
    image->release();
    check(all > 50 && good >= need * all, fmt::format("{}: {} of {} points look the same, {:.1f} off on average, worst {}", what, good, all, all ? static_cast<double>(off) / all : 0, worst));
}
// the way the game itself sends them
static void touch(std::initializer_list<CCPoint> points) {
    auto t = new CCTouch();
    auto set = [&] { auto s = CCSet::create(); s->addObject(t); return s; }; // the one who takes it also takes it out of there
    size_t i = 0;
    auto move = [&](CCPoint p) { auto const ui = CCDirector::get()->convertToUI(p); t->setTouchInfo(0, ui.x, ui.y); };
    for (auto p : points) { move(p); i++ ? CCTouchDispatcher::get()->touchesMoved(set(), nullptr) : CCTouchDispatcher::get()->touchesBegan(set(), nullptr); }
    CCTouchDispatcher::get()->touchesEnded(set(), nullptr);
    t->release();
}
static void key(enumKeyCodes k, KeyboardModifier m = KeyboardModifier::None) {
    for (auto a : {KeyboardInputData::Action::Press, KeyboardInputData::Action::Release}) { KeyboardInputData d(k, a, {}, 0, m); KeyboardInputEvent(k).send(d); }
}
static void studioSteps(auto& add) {
    using studio::Vec;
    static CCPoint corner;
    static float unit;
    static int before, channelsBefore;
    add(.1f, [] {
        std::filesystem::remove(in("last.geostudio"));
        click("studio-open"_spr);
    });
    add(.5f, [] { check(studio::testOpen(), "the studio opens"); shot("studio empty"); });
    add(.1f, [] {
        auto& d = studio::testDocument();
        check(d.w == 480 && d.h == 270, "a new canvas is there");
        press("Rectangle"), press("swatch 4"); // pink
        studio::testDrag({{40, 40}, {200, 140}});
        check(d.layer()->vector && d.layer()->shapes.size() == 1, "a rectangle");
        press("Ellipse"), press("swatch 9");
        studio::testDrag({{150, 90}, {290, 230}});
        press("Star and polygon"), press("swatch 12");
        studio::testDrag({{300, 20}, {440, 160}});
        check(d.layer()->shapes.size() == 3, "three shapes");
        press("Text"), press("swatch 3");
        studio::testDrag({{30, 250}});
        check(d.layer()->shapes.size() == 4, "a text");
        press("Line"), press("swatch 10");
        studio::testDrag({{320, 240}, {460, 190}});
        shot("studio shapes");
    });
    add(.3f, [] {
        auto& d = studio::testDocument();
        press("Move");
        auto const was = d.layer()->shapes[0].at;
        studio::testDrag({{60, 60}, {70, 65}, {80, 70}});
        check(std::abs(d.layer()->shapes[0].at.tx - was.tx - 20) < .01f && std::abs(d.layer()->shapes[0].at.ty - was.ty - 10) < .01f, "a shape moves with the mouse");
        studio::testKey(KEY_Z, true);
        check(std::abs(studio::testDocument().layer()->shapes[0].at.tx - was.tx) < .01f, "undo brings it back");
        studio::testDrag({{60, 60}}); // only that one
        studio::testDrag({{60, 60}, {40, 60}, {23, 60}});
        check(std::abs(studio::testDocument().layer()->shapes[0].at.tx - was.tx + 40) < .01f, "close to the edge it snaps to it");
        studio::testKey(KEY_Z, true);
        press("Brush"), press("layer 0"), press("swatch 15");
        studio::testDrag({{10, 200}, {80, 180}, {140, 210}, {200, 170}});
        check(!d.layers[0].vector && studio::content(studio::testCanvas().look(d, 0)).empty() == false, "the brush paints pixels");
        press("Gradient"); press("Add pixels"); press("Down"); press("Down");
        press("First color"), press("swatch 7"), press("Second color"), press("swatch 5"), press("First color");
        studio::testDrag({{0, 0}, {480, 270}});
        press("Move");
    });
    add(.8f, [] { shot("studio drawing"); });
    add(.1f, [] { // the layers
        auto& d = studio::testDocument();
        auto const names = [&] { std::string s; for (auto& l : d.layers) s += l.name + ","; return s; };
        auto const was = names();
        auto const low = studio::testWhere("layer 0"), high = studio::testWhere("layer 2");
        check(d.layers.size() == 3, was), check(high.y > low.y + 30, "three rows");
        touch({low, low + CCPoint{0, 10}, high + CCPoint{0, 12}});
        check(d.active == 2 && names() != was && was.starts_with(d.layers[2].name), "a layer can be dragged to the top: " + names());
        key(KEY_Z, KeyboardModifier::Control);
        check(names() == was, "and undo puts it back");
        touch({studio::testWhere("layer 1")}), touch({studio::testWhere("layer 1")});
    });
    add(.3f, [] { shot("studio rename"); touch({studio::testWhere("layer 0")}); });
    add(.2f, [] { check(!CCIMEDispatcher::sharedDispatcher()->hasDelegate(), "the name is done after a click"); press("Text"), press("Font"); });
    add(.3f, [] { shot("studio fonts"); press("font 1"); press("Font"); });
    add(.1f, [] { press("font 0"); press("recent 1"); press("Zoom in"); press("Fit"); press("Help"); });
    add(.4f, [] { shot("studio help"); press("Help"); press("Move"); studio::testMouse(studio::testWhere("Gradient")); });
    add(.8f, [] { shot("studio tip"); studio::testMouse(studio::testWhere("Duplicate")); });
    add(.8f, [] { shot("studio tip 2"); studio::testMouse(studio::testWhere("Redo")); });
    add(.8f, [] { shot("studio tip 3"); studio::testMouse({}); press("Adjust"); });
    add(.2f, [] { shot("studio adjust"); press("Hue", {.7f, .5f}), press("Cancel"); press("Place in level"); });
    add(.2f, [] { shot("studio place"); report(fmt::format("{} objects with a gradient", studio::testPieces())); press("Cancel"); press("New"); });
    add(.2f, [] { shot("studio new"); press("Cancel"); press("eye 0"); press("Place in level"); });
    add(.2f, [] {
        report(fmt::format("{} objects without", studio::testPieces()));
        s_canvas = studio::testCanvas().shown, corner = studio::testCorner(), unit = studio::testDocument().unit;
        before = editor()->m_objects->count();
        press("Place it");
        check(static_cast<int>(editor()->m_objects->count()) == before + static_cast<int>(studio::testPieces()), fmt::format("{} objects are in the level", editor()->m_objects->count() - before));
    });
    add(.5f, [] {
        check(!studio::testOpen(), "the studio closes");
        shot("placed selected");
        editor()->m_editorUI->deselectAll();
        editor()->m_editorUI->updateZoom(.9f);
        lookAt(corner + CCPoint{240, -135} * unit);
    });
    add(.5f, [] {
        shot("placed");
        compare("shapes", corner, unit, .97f);
        editor()->m_editorUI->undoLastAction(nullptr);
        check(static_cast<int>(editor()->m_objects->count()) == before, "undo takes all of them away");
        // the level as a file and back
        auto level = editor()->m_level;
        editor()->m_editorUI->redoLastAction(nullptr);
        level->m_levelString = ZipUtils::compressString(editor()->getLevelString(), false, 0, 0);
        auto saved = be::gmd::save(level, in("test.gmd"));
        check(saved.isOk(), "a level can be saved as a file");
        auto back = be::gmd::load(in("test.gmd"));
        if (back.isOk()) report(fmt::format("  {} {} and {} {}", level->m_levelString.size(), std::string(level->m_levelString).substr(0, 30), back.unwrap()->m_levelString.size(), std::string(back.unwrap()->m_levelString).substr(0, 30)));
        check(back.isOk() && back.unwrap()->m_levelString == level->m_levelString && back.unwrap()->m_levelName == level->m_levelName, back.isOk() ? "and is the same again" : back.unwrapErr());
        check(be::gmd::load(in("selftest.txt")).isErr(), "another file is no level");
    });
}

static double s_since;
static void pictureSteps(auto& add) {
    add(.1f, [] { std::filesystem::remove(in("last.geostudio")); click("studio-open"_spr); });
    add(.3f, [] {
        key(KEY_U);
    });
    add(.1f, [] { touch({{200, 200}, {230, 190}, {260, 160}}); });
    add(.1f, [] {
        auto& d = studio::testDocument();
        check(d.layers.size() == 2 && d.layer()->shapes.size() == 1, "a key chooses the rectangle and the mouse draws it");
        key(KEY_Z, KeyboardModifier::Control);
        check(studio::testDocument().layers.size() == 1, "Ctrl+Z");
        touch({studio::testWhere("Bucket")});
    });
    add(.1f, [] {
        touch({{200, 200}});
        check(studio::testDocument().layer()->image->get(5, 5).a == 255, "the button of the bucket works, and fills");
        key(KEY_Z, KeyboardModifier::Control);
        auto const z = editor()->m_objectLayer->getScale();
        ScrollWheelEvent().send(0., -12.);
        report(fmt::format("  the wheel zooms from {:.3f} to {:.3f}", z, editor()->m_objectLayer->getScale()));
        key(KEY_Zero, KeyboardModifier::Control);
        check(!editor()->m_objects->count(), "nothing of it reaches the editor behind");
    });
    add(.1f, [] {
        s_since = now();
        check(studio::testImport(in("editor.png")), "a png can be added");
        report(fmt::format("  took {:.2f} s", now() - s_since));
        check(!studio::testImport(in("selftest.txt")), "a text is no picture");
        press("Place in level");
        s_since = now();
    });
    add(.05f, [] { report(fmt::format("  counting took {:.2f} s, {} objects", now() - s_since, studio::testPieces())); shot("photo"); press("Cancel"); });
    add(.1f, [] { s_since = now(); press("Trace"); });
    add(.05f, [] { report(fmt::format("  tracing took {:.2f} s", now() - s_since)); });
    add(.2f, [] { shot("trace"); press("Apply"); press("Place in level"); });
    add(.2f, [] { report(fmt::format("  {} objects when traced", studio::testPieces())); press("Cancel"); press("Undo"); press("Delete"); });
    add(.1f, [] { // flat art instead of a photo
        check(studio::testImport(in("logo.png")), "the logo can be added");
        press("Place in level");
    });
    add(.1f, [] { report(fmt::format("  logo: {} objects", studio::testPieces())); press("Cancel"); press("Trace"); });
    add(.1f, [] { shot("trace logo"); press("Apply"); press("Place in level"); });
    add(.1f, [] { report(fmt::format("  logo: {} objects when traced", studio::testPieces())); press("Cancel"); press("Undo"); press("Undo"); });
    add(.2f, [] {
        std::ofstream(in("test.svg")) << R"x(<svg viewBox="0 0 100 60"><g transform="translate(50 30)"><path d="M0 25 C-50 -5 -20 -35 0 -12 C20 -35 50 -5 0 25Z" fill="#e5383b" stroke="white" stroke-width="2"/></g><circle cx="12" cy="12" r="8" fill="gold" fill-opacity=".5"/><rect x="80" y="40" width="15" height="15" rx="4" fill="#3a6bff"/></svg>)x";
        check(studio::testImport(in("test.svg")), "an svg can be added");
        auto& shapes = studio::testDocument().layer()->shapes;
        check(shapes.size() == 3, "with three shapes");
        auto const a = shapes[0].at, b = shapes[2].at;
        studio::testDrag({{240, 130}, {250, 130}, {260, 135}});
        auto const a2 = shapes[0].at, b2 = shapes[2].at; // as it may snap to the canvas they don't move by exactly that
        check(std::abs(a2.tx - a.tx - 20) < 7 && std::abs((a2.tx - a.tx) - (b2.tx - b.tx)) < .01f && std::abs((a2.ty - a.ty) - (b2.ty - b.ty)) < .01f, "all of them move together");
        studio::testDrag({{260, 135}});
        studio::testDrag({{260, 135}, {250, 135}});
        check(shapes[0].at.tx < a2.tx - 2 && shapes[2].at == b2, "and after a click only that one");
        studio::testKey(KEY_Z, true), studio::testKey(KEY_Z, true);
        check(studio::testDocument().layer()->shapes[2].at == b, "undo");
    });
    add(.3f, [] {
        shot("svg");
        press("Adjust"); press("Hue", {.8f, .5f}); press("Apply");
        studio::testKey(KEY_Z, true);
        press("Flip"); press("Turn"); press("Duplicate"); press("lock 1"); press("lock 1"); press("Crop");
        auto const& d = studio::testDocument();
        check(d.w < 480 && d.h <= 270, fmt::format("cropped to {} x {}", d.w, d.h));
        studio::testKey(KEY_Escape, false);
    });
    add(.5f, [] { check(!studio::testOpen(), "Esc closes it"); click("studio-open"_spr); });
    add(.3f, [] { check(studio::testDocument().layers.size() > 1, "the drawing is still there"); press("Close"); });
    // the rest of the mod
    add(.3f, [] {
        auto ui = editor()->m_editorUI;
        auto all = CCArray::create();
        for (int i = 0; i < 3; i++) all->addObject(editor()->createObject(1, {300.f + 40 * i, 200.f + 50 * i}, true));
        ui->selectObjects(all, true);
        ui->alignObjects(all, true);
        ui->updateButtons();
    });
    add(.2f, [] { shot("selected"); editor()->m_editorUI->onPause(nullptr); });
    add(.6f, [] { shot("pause"); });
    add(.2f, [] {
        check(editor()->m_editorUI->m_isPaused, "the pause menu opens");
        click("about"_spr);
    });
    add(.6f, [] { shot("about"); });
}

static void restSteps(auto& add) {
    add(.1f, [] {
        auto ui = editor()->m_editorUI;
        auto all = CCArray::create();
        for (int i = 0; i < 3; i++) {
            auto o = editor()->createObject(1, {300.f + 40 * i, 200.f + 50 * i}, true);
            o->m_editorLayer = i, o->m_zOrder = i * 2;
            all->addObject(o);
        }
        ui->selectObjects(all, true);
        ui->updateButtons();
        ui->editGroup(nullptr);
    });
    add(.5f, [] {
        auto popup = CCScene::get()->getChildByType<SetGroupIDLayer>(0);
        for (auto [id, shows] : {std::pair{"editor-layer-input", "0..2"}, {"z-order-input", "2..4"}}) {
            auto input = typeinfo_cast<TextInput*>(byId(popup, id));
            check(input && std::string(input->getString()) == shows, fmt::format("mixed values of {}: {}", id, input ? std::string(input->getString()) : "nothing"));
        }
    });
    add(.1f, [] { shot("group"); CCScene::get()->getChildByType<SetGroupIDLayer>(0) ? CCScene::get()->getChildByType<SetGroupIDLayer>(0)->keyBackClicked() : report("  no group popup in the scene"); });
    add(.4f, [] { editor()->m_editorUI->editColor(); });
    add(.5f, [] { shot("color"); if (auto p = CCScene::get()->getChildByType<CustomizeObjectLayer>(0)) p->keyBackClicked(); });
    add(.4f, [] {
        auto level = editor()->m_level;
        editor()->saveLevel();
        check(level->m_levelString.size() > 100, "the level gets saved");
        auto const folder = be::stdPath(Mod::get()->getSaveDir()) / "quicksave";
        check(std::filesystem::exists(folder) && !std::filesystem::is_empty(folder), "with a quick save");
        auto const before = Backup::load(level).size();
        auto const made = Backup::create(level, false);
        check(made.isOk(), made.isOk() ? "a backup can be made" : made.unwrapErr());
        auto const all = Backup::load(level);
        check(all.size() == before + 1 && all[0]->getLevel()->m_levelString == level->m_levelString, fmt::format("{} backups, and the new one is the same level", all.size()));
        if (!all.empty()) check(all[0]->deleteThis().isOk(), "and can be deleted");
    });
    add(.3f, [] { editor()->m_editorUI->onPlaytest(nullptr); });
    add(1, [] { check(editor()->m_playbackMode == PlaybackMode::Playing, "playtest runs"); shot("playtest"); editor()->m_editorUI->onStopPlaytest(nullptr); });
    add(.4f, [] { tinker::ui::SettingsPopup::create(false)->show(); });
    add(.8f, [] { shot("settings"); });
    add(.1f, [] { CCDirector::get()->replaceScene(MenuLayer::scene(false)); });
    add(1, [] {
        check(!editor(), "the editor closes");
        CCDirector::get()->replaceScene(EditLevelLayer::scene(static_cast<GJGameLevel*>(LocalLevelManager::get()->m_localLevels->objectAtIndex(0))));
    });
    add(1, [] { shot("level page"); });
}

static void gapSteps(auto& add) {
    static std::string saved;
    add(.1f, [] { click("gap-tools-open"_spr); });
    for (int mode : {4, 0, 1}) {
        add(.3f, [=] { eut::panelSet({mode, 1, false, 240}, 3.02); click("Limits"); });
        add(.3f, [=] { shot("limits" + std::to_string(mode)); pictures("Limits"); });
    }
    add(.1f, [] { eut::panelSet({eut::sim::Wave, 0, true, 48000}, 3.02); click("Gaps"); });
    // tunnels of slopes
    for (auto [kind, height, wide] : {std::tuple{2, 10.f, 30.f}, {3, 8.2f, 60.f}}) {
        add(.2f, [=] { click("Gaps"); eut::panelSet({eut::sim::Wave, 1, true, 48000}, height); lookAt({600, 300}); });
        add(.1f, [=] { click(eut::kKinds[kind]); });
        add(.2f, [] { click("Make it here"); });
        add(.4f, [=] {
            shot("slopes" + std::to_string(kind)), pictures("Gaps");
            float lo = 0, hi = 0, off = 0;
            int slopes = 0;
            for (auto o : CCArrayExt<GameObject*>(editor()->m_objects)) if (o->m_objectType == GameObjectType::Slope) {
                auto const b = o->getObjectRect();
                bool const top = eut::sim::Object{.slope = static_cast<uint8_t>(o->m_slopeDirection)}.top();
                float const y = b.getMinY(), line = (b.getMinX() - 600) * 30 / wide; // the slanted side starts at the lower left
                slopes++, (top ? hi : lo) = y - line, off = std::max(off, std::abs(y - line - 300) - height / 2);
                check(o->m_slopeUphill && std::abs(b.size.width - wide) < .01f && std::abs(b.size.height - 30) < .01f, "it goes up to the right");
            }
            report(fmt::format("{} slopes, {:.4f} high", slopes, hi - lo));
            check(slopes == 8 && std::abs(hi - lo - height) < .001f && off < .001f, "it is as high as asked, all the way");
            while (editor()->m_objects->count()) editor()->removeObject(static_cast<GameObject*>(editor()->m_objects->objectAtIndex(0)), true);
        });
    }
    add(.1f, [] { click("Blocks"); });
    add(.1f, [] { eut::panelSet({eut::sim::Wave, 0, true, 48000}, 3.02); });
    for (auto [part, says] : {std::pair{-.1f, "0.00%"}, {2.f, "100.00%"}, {.5f, "50.00%"}}) { // of a level with one object at 600, so 940 long
        add(.1f, [=] {
            if (!editor()->m_objects->count()) editor()->createObject(1, {600, 300}, true);
            auto layer = editor()->m_objectLayer;
            layer->setPositionX(CCDirector::get()->getWinSize().width / 2 - part * 940 * layer->getScale());
        });
        add(.2f, [=] {
            auto label = typeinfo_cast<CCLabelBMFont*>(editor()->m_editorUI->m_positionSlider->getChildByID("percentage"_spr));
            check(label && says == std::string(label->getString()), fmt::format("the slider says {}: {}", says, label ? label->getString() : "nothing"));
        });
    }
    add(.1f, [] { shot("slider"); Ref o = static_cast<GameObject*>(editor()->m_objects->objectAtIndex(0)); editor()->removeObject(o, true); /* the game uses it after taking it out, so it must not be the last one that has it */ });
    add(.2f, [] { lookAt({600, 300}); });
    add(.2f, [] { click("Make it here"); });
    add(.4f, [] {
        shot("gaps");
        check(editor()->m_objects->count() == 8, fmt::format("{} blocks", editor()->m_objects->count()));
        report(fmt::format("the gap is {:.5f}", freeRoom()));
        check(std::abs(freeRoom() - 3.02f) < .0003f, "it is as tight as asked");
        // and walls, or it just flies around it
        editor()->createObjectsFromString("1,1,2,600,3,358.51,128,1,129,9.8;1,1,2,600,3,91.49,128,1,129,7;", true, true);
        saved = std::string(editor()->getLevelString());
    });
    add(.1f, [] { CCDirector::get()->replaceScene(MenuLayer::scene(false)); });
    add(1, [] { // a level that was saved and opened again
        auto level = GJGameLevel::create();
        level->m_levelName = "Utils Test 2";
        level->m_levelType = GJLevelType::Editor;
        level->m_levelString = saved;
        LocalLevelManager::get()->m_localLevels->insertObject(level, 0);
        CCDirector::get()->replaceScene(LevelEditorLayer::scene(level, false));
    });
    add(2, [] {
        report(fmt::format("the gap is {:.5f} after saving", freeRoom()));
        check(std::abs(freeRoom() - 3.02f) < .0003f, "saving keeps it");
        click("gap-tools-open"_spr);
    });
    add(.3f, [] { click("Pathfinder"); });
    add(.2f, [] { lookAt({400, 260}); });
    add(.1f, [] { click("Start here"); eut::panelSet({eut::sim::Wave, 0, true, 48000}, 3.02); });
    add(.2f, [] { lookAt({760, 300}); });
    add(.1f, [] { click("End here"); });
    add(.2f, [] { lookAt({600, 300}); click("Find a way"); });
    add(.1f, [] {
        report(eut::panelSaid());
        double const tps = std::atof(eut::panelSaid().c_str());
        check(tps > 20000 && tps < 100000, "finds a way, and at the rate that such a gap takes");
    }, [] { return !eut::panelSaid().empty(); });
    add(.4f, [] {
        shot("finder"), pictures("Pathfinder");
    });
}

static std::vector<CCPoint> places() {
    std::vector<CCPoint> all;
    for (auto o : CCArrayExt<GameObject*>(editor()->m_objects)) all.push_back(o->getPosition());
    return all;
}
static std::string placesText() { std::string s; for (auto p : places()) s += fmt::format(" {:.1f},{:.1f}", p.x, p.y); return s; }
static void clear() { editor()->m_editorUI->deselectAll(); while (editor()->m_objects->count()) { Ref o = static_cast<GameObject*>(editor()->m_objects->objectAtIndex(0)); editor()->removeObject(o, true); } }
static CCPoint seen(CCPoint level) { return editor()->m_objectLayer->convertToWorldSpace(level); }
static void set(char const* key, auto v) { Mod::get()->setSettingValue(key, v); }
static std::filesystem::path structuresFolder() { return in("structures"); }

// what gets copied, stamped, saved and repeated
static void structureSteps(auto& add) {
    add(.1f, [] {
        std::filesystem::remove_all(structuresFolder()); // of the test copy
        auto ui = editor()->m_editorUI;
        lookAt({600, 300});
        auto all = CCArray::create();
        for (auto [id, at] : {std::pair{1, CCPoint{495, 225}}, {8, {525, 225}}, {289, {555, 225}}}) all->addObject(editor()->createObject(id, at, true));
        auto turned = static_cast<GameObject*>(all->objectAtIndex(1));
        turned->setRotation(30);
        ui->selectObjects(all, true), ui->updateButtons();
        look::testMouse = seen({700, 320});
        ui->doCopyObjects(false);
        ui->doPasteObjects(false);
        auto const p = places();
        check(p.size() == 6 && ccpDistance(p[3], {675, 315}) < .1f && ccpDistance(p[5], {735, 315}) < .1f, "it gets pasted at the mouse, and on the grid:" + placesText());
        check(ui->getSelectedObjects()->count() == 3, "and is selected");
        ui->undoLastAction(nullptr);
        check(places().size() == 3, "undo takes all of it away");
        ui->redoLastAction(nullptr);
        check(places().size() == 6, "redo brings it back");
        ui->undoLastAction(nullptr);
        set("paste-at-mouse", false);
        ui->doPasteObjects(false);
        check(places().size() == 6, "the way of the game still works:" + placesText());
        ui->undoLastAction(nullptr);
        set("paste-at-mouse", true);
        // flipping and turning like the game does
        typeinfo_cast<CCMenuItem*>(byId(byId(CCScene::get(), "toolbar-categories-menu"), "edit-button"))->activate();
        ui->selectAll();
        std::string const before = ui->copyObjects(ui->getSelectedObjects(), false, true);
        for (auto [what, mine, name] : {std::tuple{command::FlipX, structures::flipped(structures::read(before), false), "flip"}, {command::FlipY, structures::flipped(structures::read(before), true), "flip down"}, {command::RotateCW, structures::turned(structures::read(before), 90), "turn"}}) {
            ui->transformObjectCall(what);
            auto const theirs = structures::read(std::string(ui->copyObjects(ui->getSelectedObjects(), false, true)));
            bool same = theirs.size() == mine.size();
            auto num = [](structures::Object const& o, char const* k) { auto v = structures::get(o, k); return v ? structures::number(*v) : 0; };
            auto const a = structures::box(theirs), b = structures::box(mine); // the game may turn around another middle
            for (size_t i = 0; same && i < mine.size(); i++) {
                for (auto k : {"4", "5"}) same &= num(theirs[i], k) == num(mine[i], k);
                same &= std::abs(std::remainder(num(theirs[i], "6") - num(mine[i], "6"), 360)) < .01 && std::abs(num(theirs[i], "2") - a.x() - num(mine[i], "2") + b.x()) < .01 && std::abs(num(theirs[i], "3") - a.y() - num(mine[i], "3") + b.y()) < .01;
            }
            check(same, std::string(name) + " is the same as with the button of the game");
            if (!same) report("  game " + structures::write(theirs)), report("  mine " + structures::write(mine));
            ui->undoLastAction(nullptr);
        }
    });
    add(.1f, [] { // the keys of the game itself
        auto ui = editor()->m_editorUI;
        auto press = [&](enumKeyCodes k) {
            auto d = CCDirector::get()->getKeyboardDispatcher();
            d->updateModifierKeys(false, true, false, false);
            check(d->getControlKeyPressed(), "Ctrl is down");
            d->dispatchKeyboardMSG(k, true, false, 0), d->dispatchKeyboardMSG(k, false, false, 0);
            d->updateModifierKeys(false, false, false, false);
        };
        ui->selectAll();
        look::testMouse = seen({700, 320});
        press(KEY_C), press(KEY_V);
        check(places().size() == 6 && ccpDistance(places()[3], {675, 315}) < .1f, "Ctrl+C and Ctrl+V of the game:" + placesText());
        ui->undoLastAction(nullptr);
        ui->selectAll();
        press(KEY_D);
        check(places().size() == 6 && ccpDistance(places()[3], places()[0]) < .1f, "Ctrl+D leaves it where it is:" + placesText());
        ui->undoLastAction(nullptr);
    });
    add(.1f, [] {
        auto ui = editor()->m_editorUI;
        ui->selectAll();
        float const was = static_cast<GameObject*>(editor()->m_objects->objectAtIndex(0))->getRotation();
        for (auto [id, by] : {std::pair{"keybind-rotate-45-cw", 45.f}, {"keybind-rotate-45-ccw", 0.f}}) {
            KeybindSettingPressedEventV3(Mod::get(), id).send(Keybind(), true, false, 0.);
            check(std::abs(static_cast<GameObject*>(editor()->m_objects->objectAtIndex(0))->getRotation() - was - by) < .1f, std::string("turns by 45: ") + id);
        }
    });
    add(.1f, [] { look::testMouse = seen({700, 360}); editor()->m_editorUI->deselectAll(); key(KEY_B, KeyboardModifier::Control); });
    add(.2f, [] {
        check(byId(CCScene::get(), "stamp"_spr), "Ctrl+B shows it at the mouse");
        shot("stamp");
        key(KEY_E);
    });
    add(.2f, [] {
        shot("stamp turned");
        touch({seen({700, 360})}), touch({seen({640, 360})});
        check(places().size() == 9, "every click places it:" + placesText());
        touch({seen({700, 360}) - CCPoint{0, 4000}});
        check(places().size() == 9, "but not on the buttons");
        key(KEY_Escape);
    });
    add(.2f, [] {
        check(!byId(CCScene::get(), "stamp"_spr), "Esc ends it");
        auto ui = editor()->m_editorUI;
        ui->undoLastAction(nullptr), ui->undoLastAction(nullptr);
        check(places().size() == 3, "two undos for two clicks");
        ui->selectAll();
        key(KEY_X, KeyboardModifier::Control);
        check(places().empty(), "Ctrl+X cuts");
        ui->undoLastAction(nullptr);
        check(places().size() == 3, "and undo brings it back");
        ui->selectAll();
        key(KEY_C, KeyboardModifier::Control | KeyboardModifier::Shift);
    });
    add(.3f, [] {
        check(structures::saved().size() == 1 && structures::read(structures::saved()[0].second).size() == 3, "Ctrl+Shift+C saves it");
        check(byId(CCScene::get(), "structures"_spr), "and shows it");
        for (int i = 0; i < 9; i++) std::ofstream(structuresFolder() / fmt::format("Saved {}.txt", i)) << "1," << std::array{1, 8, 35, 36, 289, 84, 1332, 1705, 467}[i] << ",2,300,3,195;1,1,2,330,3,195;";
        std::ofstream(structuresFolder() / "broken.txt") << "no objects, 1,2,3;;;,";
        key(KEY_V, KeyboardModifier::Control | KeyboardModifier::Shift);
    });
    add(.2f, [] { check(!byId(CCScene::get(), "structures"_spr), "its key closes it"); key(KEY_V, KeyboardModifier::Control | KeyboardModifier::Shift); });
    add(.6f, [] { check(structures::saved().size() == 10, "broken files are left out"); look::testMouse = seen({700, 360}); click("structure Saved 8"); });
    add(.3f, [] { check(byId(CCScene::get(), "stamp"_spr), "a click on one stamps it"); shot("structures"); pictures("Structures", {"structures"_spr}); key(KEY_Escape); click("Delete structure"); });
    add(.2f, [] { shot("structures delete"); click("Delete"); });
    add(.2f, [] { check(structures::saved().size() == 9, "it can be deleted"); click("Copied"); });
    add(.3f, [] { shot("structures copied"); click("Repeat"); });
    add(.2f, [] {
        auto ui = editor()->m_editorUI;
        ui->selectAll(), ui->updateButtons();
        click("Its height");
    });
    add(.2f, [] { shot("structures repeat"); click("Repeat it"); });
    add(.2f, [] {
        auto const p = places();
        check(p.size() == 12 && ccpDistance(p[3], p[0] + (p[6] - p[3])) < .1f, "repeated 3 times:" + placesText());
        editor()->m_editorUI->undoLastAction(nullptr);
        check(places().size() == 3, "one undo for all");
        click("X"), clear();
        std::filesystem::remove_all(structuresFolder());
        look::testMouse.reset();
    });
}

// the clean editor, the themes, the settings page and the search
static void lookSteps(auto& add) {
    add(.1f, [] {
        auto ui = editor()->m_editorUI;
        auto all = CCArray::create();
        for (int i = 0; i < 4; i++) all->addObject(editor()->createObject(i ? 1 : 8, {500.f + 30 * i, 225.f}, true));
        lookAt({560, 260}), ui->selectObjects(all, true), ui->updateButtons();
    });
    for (auto [button, name] : {std::pair{"edit-button", "edit"}, {"delete-button", "delete"}, {"view-button", "view"}, {"build-button", "build"}}) {
        add(.2f, [=] { typeinfo_cast<CCMenuItem*>(byId(byId(CCScene::get(), "toolbar-categories-menu"), button))->activate(); });
        add(.4f, [=] { shot(std::string("clean ") + name); });
    }
    add(.1f, [] { auto i = byId(CCScene::get(), "copy-button"); look::testMouse = i->convertToWorldSpace(i->getContentSize() / 2); });
    add(.8f, [] { shot("clean tip"); look::testMouse.reset(); });
    add(.1f, [] {
        set("look-clean", false);
    });
    add(.3f, [] {
        int faces = 0, hidden = 0;
        auto count = [&](auto& self, CCNode* n) -> void { faces += n->getID() == "face"_spr || n->getID() == "card"_spr; if (auto i = typeinfo_cast<CCMenuItemSprite*>(n)) hidden += i->getNormalImage() && !i->getNormalImage()->isVisible(); for (auto c : CCArrayExt<CCNode*>(n->getChildren())) self(self, c); };
        count(count, editor()->m_editorUI);
        check(!faces, fmt::format("turned off nothing of it is left, {} hidden pictures", hidden));
        shot("clean off");
        set("look-clean", true);
    });
    add(.3f, [] { shot("clean again"); set("look-names", false); });
    add(.3f, [] { shot("clean no names"); set("look-names", true); click("settings-open"_spr); });
    add(.4f, [] { shot("settings look"); pictures("Settings", {"settings"_spr, "EditorUI"}); click("theme Midnight"); });
    add(.2f, [] { click("color Green"); });
    add(.4f, [] { check(Mod::get()->getSettingValue<std::string>("look-base") == "Midnight", "a theme can be chosen"); shot("settings midnight"); });
    for (auto page : {"Structures", "Editor", "Grid", "Keys", "More"}) { add(.1f, [=] { click(std::string("page ") + page); }); add(.3f, [=] { shot(std::string("settings ") + page); }); }
    add(.1f, [] { click("page Editor"); });
    add(.1f, [] { bool const was = Mod::get()->getSettingValue<bool>("view-menu"); click("view-menu"); check(Mod::get()->getSettingValue<bool>("view-menu") != was, "a switch switches"); });
    add(.1f, [] { click("view-menu"); click("page Keys"); });
    add(.1f, [] { click("keybind-settings"); });
    add(.1f, [] { key(KEY_F7); check(Mod::get()->getSettingValue<std::vector<Keybind>>("keybind-settings") == std::vector{Keybind(KEY_F7, KeyboardModifier::None)}, "a key can be changed"); Mod::get()->getSetting("keybind-settings")->reset(); });
    add(.1f, [] { set("look-base", std::string("Light")); click("page Look"); });
    add(.4f, [] { shot("settings light"); key(KEY_Escape); });
    add(.3f, [] { check(!byId(CCScene::get(), "settings"_spr), "Esc closes the settings"); shot("clean light"); click("gap-tools-open"_spr); });
    add(.4f, [] { shot("gaps light"); click("X"); click("studio-open"_spr); });
    add(.5f, [] { shot("studio light"); set("look-base", std::string("Black")), set("look-accent", ccColor3B{62, 122, 242}); });
    add(.4f, [] { shot("studio black"); press("Close"); });
    add(.5f, [] { shot("clean black"); set("look-base", std::string("Plum")), set("look-accent", ccColor3B{236, 78, 152}); key(KEY_K, KeyboardModifier::Control); });
    add(.3f, [] { check(byId(CCScene::get(), "search"_spr), "Ctrl+K opens the search"); shot("search"); if (auto t = typeinfo_cast<TextInput*>(byId(CCScene::get(), "What do you want to do?"))) t->setString("gri", true); });
    add(.3f, [] { shot("search grid"); key(KEY_Escape); });
    add(.2f, [] { key(KEY_K, KeyboardModifier::Control); });
    add(.2f, [] { if (auto t = typeinfo_cast<TextInput*>(byId(CCScene::get(), "What do you want to do?"))) t->setString("struct settings", true); });
    add(.2f, [] { key(KEY_Enter); });
    add(.3f, [] { check(byId(CCScene::get(), "settings"_spr) && !byId(CCScene::get(), "search"_spr), "Enter does what was found"); key(KEY_Escape); });
    add(.3f, [] { editor()->m_editorUI->onPlaytest(nullptr); });
    add(.6f, [] { shot("clean playtest"); editor()->m_editorUI->onStopPlaytest(nullptr); });
    add(.3f, [] { editor()->m_editorUI->showUI(false); });
    add(.3f, [] { shot("clean hidden"); editor()->m_editorUI->showUI(true); });
    add(.3f, [] { shot("clean shown"); });
}

static void steps(std::string const& which) {
    auto add = [](float wait, std::function<void()> f, std::function<bool()> until = {}) { s_steps.push_back({wait, std::move(f), std::move(until)}); };
    add(.1f, [] {
        auto level = GJGameLevel::create();
        level->m_levelName = "Studio Test";
        level->m_levelType = GJLevelType::Editor;
        LocalLevelManager::get()->m_localLevels->insertObject(level, 0);
        CCDirector::get()->replaceScene(LevelEditorLayer::scene(level, false));
    });
    add(2, [] { check(editor(), "the editor opens"); shot("editor"); });
    add(.1f, [] { // what lies on top of each other
        std::vector<std::pair<std::string, CCRect>> all;
        auto look = [&](auto& self, CCNode* n) -> void {
            if (!n->isVisible()) return;
            if (auto i = typeinfo_cast<CCMenuItem*>(n)) {
                auto const a = i->convertToWorldSpace({0, 0}), b = i->convertToWorldSpace(i->getContentSize());
                all.push_back({fmt::format("{}/{}", i->getParent()->getID(), i->getID()), {a.x, a.y, b.x - a.x, b.y - a.y}});
            } else for (auto c : CCArrayExt<CCNode*>(n->getChildren())) self(self, c);
        };
        look(look, editor()->m_editorUI);
        auto const win = CCDirector::get()->getWinSize();
        for (size_t i = 0; i < all.size(); i++) for (size_t k = i + 1; k < all.size(); k++) {
            auto const &a = all[i].second, &b = all[k].second;
            float const w = std::min(a.getMaxX(), b.getMaxX()) - std::max(a.getMinX(), b.getMinX()), h = std::min(a.getMaxY(), b.getMaxY()) - std::max(a.getMinY(), b.getMinY());
            if (w > 4 && h > 4 && a.getMinX() < win.width && a.getMaxX() > 0) report(fmt::format("overlap {} and {} by {:.0f}x{:.0f} at {:.0f},{:.0f}", all[i].first, all[k].first, w, h, a.getMidX(), a.getMidY()));
        }
        for (auto& [id, r] : all) if (r.getMinY() > win.height - 40 || (r.getMinX() < 75 && r.getMinY() < 70)) report(fmt::format("button {} at {:.0f},{:.0f} size {:.0f}x{:.0f}", id, r.getMidX(), r.getMidY(), r.size.width, r.size.height));
    });
    add(.1f, [] { click("view-button"); });
    add(.4f, [] { check(alpha::editor_tabs::getTab("view"_spr), "our page is in the View tab"); shot("view"); alpha::editor_tabs::getMode(alpha::editor_tabs::View)->switchTab("view"_spr); });
    add(.4f, [] { shot("view ours"); click("build-button"); });
    if (which == "structures") structureSteps(add); else if (which == "look") lookSteps(add); else if (which == "gaps") gapSteps(add); else if (which == "rest") restSteps(add); else if (which == "pictures") pictureSteps(add); else studioSteps(add);
    add(.5f, [] { finish("everything"); });
}

struct $modify(MenuLayer) {
    bool init() {
        if (!MenuLayer::init()) return false;
        static bool started = false;
        if (std::exchange(started, true) || !Mod::get()->getLaunchArgument("test")) return true;
        if (CCEGLView::get()->getIsFullscreen()) finish("not windowed");
        steps(*Mod::get()->getLaunchArgument("test"));
        CCScheduler::get()->scheduleUpdateForTarget(new Runner(), 0, false);
        return true;
    }
};
// test copies must never be fullscreen
struct $modify(EditorPauseLayer) {
    static void onModify(auto& self) { (void)self.setHookPriorityAfterPost("EditorPauseLayer::init", "geode.node-ids"); }
    bool init(LevelEditorLayer* editor) {
        if (!EditorPauseLayer::init(editor)) return false;
        for (auto c : CCArrayExt<CCNode*>(getChildren())) if (!std::string(c->getID()).empty()) report(fmt::format("  pause has {} ({})", c->getID(), c->getChildrenCount()));
        return true;
    }
};
struct $modify(GameManager) {
    bool getGameVariable(char const* key) { return std::string_view(key) == "0025" || GameManager::getGameVariable(key); }
};
struct $modify(CCEGLView) {
    void toggleFullScreen(bool, bool, bool fix) { CCEGLView::toggleFullScreen(false, false, fix); }
};
