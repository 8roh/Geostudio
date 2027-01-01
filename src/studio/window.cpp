// The window of the Studio. Everything in it is a zone: a rectangle that knows what happens when it gets pressed
#include "look.hpp"
#include "place.hpp"
#include "windows.hpp"
#include <Geode/Geode.hpp>
#include <Geode/modify/EditorUI.hpp>
#include <Geode/ui/NineSlice.hpp>
#include <Geode/ui/TextInput.hpp>
#include <Geode/utils/async.hpp>
#include <Geode/utils/file.hpp>
#include <Geode/utils/Keyboard.hpp>
#include <utils/Path.hpp>

using namespace geode::prelude;

namespace studio {

using namespace look;
static constexpr float kGap = 5, kTop = 41, kLeft = 44, kRight = 124, kLow = 17; // of the cards around the canvas

enum class Tool { Move, Brush, Eraser, Bucket, Gradient, Wand, Dropper, Rect, Ellipse, Star, Line, Pen, Text, Hand };
struct ToolInfo { char const *icon, *name, *help; enumKeyCodes key; };
static constexpr ToolInfo kTools[] = {
    {"move", "Move", "Drag to move, the corners to scale, the dot above to turn. Click a shape to choose only that one, Esc for all. Shift: freely, or in steps", KEY_V},
    {"brush", "Brush", "Paints pixels, or a line with points on a layer of shapes. Right click takes a color", KEY_B},
    {"eraser", "Eraser", "Erases pixels, or whole shapes on a layer of shapes", KEY_E},
    {"bucket", "Bucket", "Fills everything with nearly the same color", KEY_G},
    {"gradient", "Gradient", "Drag from the first color to the second one", KEY_D},
    {"wand", "Magic eraser", "Click on a background to remove it", KEY_W},
    {"dropper", "Eyedropper", "Takes the color you click on", KEY_I},
    {"rect", "Rectangle", "Drag one. Shift: a square", KEY_U},
    {"ellipse", "Ellipse", "Drag one. Shift: a circle", KEY_O},
    {"star", "Star and polygon", "Drag one, its corners are up there", KEY_S},
    {"line", "Line", "Drag one. Shift: in steps of 45 degrees", KEY_L},
    {"pen", "Pen", "Click for corners, drag for curves. Enter ends it, the first point closes it, Backspace takes one back", KEY_P},
    {"text", "Text", "Type it up there, then click where it goes", KEY_T},
    {"hand", "Hand", "Drag to look around, also with Space or the middle mouse button. The wheel zooms", KEY_H},
};

// stays while the game is open
struct Options {
    Tool tool = Tool::Brush;
    Hsv color[2] = {{330, .66f, .91f}, {260, .55f, .92f}};
    float alpha[2] = {1, 1};
    int picked = 0; // which of the two
    float size = 10, hardness = 1, opacity = 1, tolerance = .12f, width = 4, inner = .45f, dim = .55f, textSize = 48;
    int corners = 5, font = -1;
    bool mirror = false, fill = true, outline = false, round = false, bold = true, italic = false;
    std::string text = "Text";
    PlaceOptions place;
    std::vector<Color> recent; // the newest is the first
};
static Options s_o;

static std::filesystem::path lastFile() { return be::stdPath(Mod::get()->getSaveDir()) / "last.geostudio"; }
static std::string shorter(double v) { auto s = fmt::format("{:.1f}", v); if (s.ends_with(".0")) s.resize(s.size() - 2); return s; }
static std::string thousands(size_t n) { auto s = std::to_string(n); for (int i = static_cast<int>(s.size()) - 3; i > 0; i -= 3) s.insert(i, ","); return s; }
static void say(std::string const& text, NotificationIcon icon = NotificationIcon::Info) { Notification::create(text, icon)->show(); }
static ccColor3B rgb(Color c) { return {c.r, c.g, c.b}; }

class Window;
static Window* s_open = nullptr;

class Window : public CCLayer {
    struct Zone { CCRect at; std::string id, tip; std::function<void(CCPoint)> down, drag; std::function<void()> up; };
    enum class Panel { None, New, Adjust, Trace, Place, Fonts, Help };
    enum Side { Up, Left, Right, Low, Front }; // where a part of the window belongs

    EditorUI* m_ui = nullptr;
    Document m_doc;
    Canvas m_canvas;
    std::vector<Document> m_history;
    int m_now = 0;
    CCPoint m_corner; // the upper left one of the canvas in the level
    CCPoint m_cameraBefore;
    float m_zoomBefore = 1;

    CCLayerColor* m_dim = nullptr;
    CCNode *m_world = nullptr, *m_chrome = nullptr;
    std::array<CCNode*, 5> m_sides{};
    CCNode* m_in = nullptr; // where new parts go
    CCSprite* m_picture = nullptr;
    CCDrawNode *m_shade = nullptr, *m_over = nullptr;
    NineSlice *m_glow = nullptr, *m_drop = nullptr, *m_chipBack = nullptr; // below the mouse, where a layer goes to, and how big something is
    Label *m_position = nullptr, *m_zoomText = nullptr, *m_objects = nullptr, *m_chip = nullptr;
    CCNode *m_hint = nullptr, *m_pill = nullptr;
    CCPoint m_pillAt, m_pillTo; // moves to the chosen tool
    float m_time = 0, m_opened = 0, m_popped = 0;
    std::vector<Ref<CCTexture2D>> m_thumbs;

    std::vector<Zone> m_zones;
    std::optional<Zone> m_held;
    std::string m_hovered;
    float m_hoverTime = 0;
    bool m_build = true, m_closing = false, m_pressed = false, m_space = false, m_shift = false, m_restore = true;
    float m_scroll = 0, m_fontScroll = 0;
    int m_drag = -1, m_dropAt = -1, m_rename = -1, m_clicked = -1; // layers
    float m_clickedAt = -1;
    bool m_empty = true;

    // what is happening on the canvas
    std::optional<Stroke> m_stroke;
    Loop m_points; // of the line that gets drawn
    Vec m_from, m_to;
    std::optional<CCPoint> m_pan; // where the mouse was
    int m_shape = -1, m_grab = -1;
    Affine m_start, m_together; // what moves all shapes of a layer
    std::vector<Shape> m_shapesBefore;
    struct Knot { Vec at, out; };
    std::vector<Knot> m_path;
    bool m_bending = false;

    Panel m_panel = Panel::None;
    Adjust m_adjust;
    struct { int colors = 8, least = 12; float smooth = .7f; } m_trace;
    struct { int w = 16, h = 9, detail = 30; } m_new;
    Ref<CCNode> m_keep;
    std::vector<std::pair<bool, float>> m_guides; // what the moved thing snapped to: up and down or not, and where

    // how many objects it takes gets counted next to the game
    struct Count { std::atomic<bool> done = false; std::vector<Piece> found; int channels = 0; };
    std::shared_ptr<Count> m_counting;
    std::vector<Piece> m_pieces;
    int m_channels = 0;
    float m_still = 0;
    bool m_count = true;

    static CCSize screen() { return CCDirector::get()->getWinSize(); }
    bool shift() const { return m_shift; }
    static CCRect area() { auto const win = screen(); return {2 * kGap + kLeft, 2 * kGap + kLow, win.width - 4 * kGap - kLeft - kRight, win.height - 4 * kGap - kTop - kLow}; } // between the cards
    CCLayer* objects() const { return m_ui->m_editorLayer->m_objectLayer; }
    float zoom() const { return objects()->getScale() * m_doc.unit; } // points of the screen per pixel
    Vec toCanvas(CCPoint at) const { auto const l = objects()->convertToNodeSpace(at); return {(l.x - m_corner.x) / m_doc.unit, (m_corner.y - l.y) / m_doc.unit}; }
    CCPoint toScreen(Vec v) const { return objects()->convertToWorldSpace(m_corner + CCPoint{v.x, -v.y} * m_doc.unit); }
    Color color(int i) const { return toColor(s_o.color[i], static_cast<uint8_t>(std::lround(s_o.alpha[i] * 255))); }
    Color color() const { return color(s_o.picked); }

public:
    static Window* create(EditorUI* ui) {
        auto w = new Window();
        w->m_ui = ui;
        w->init();
        w->autorelease();
        return w;
    }
    void leave() { m_closing = true; }

#ifdef GEOSTUDIO_SELFTEST
    bool testClick(std::string const& id, CCPoint part) {
        if (std::exchange(m_build, false)) build();
        for (size_t i = m_zones.size(); i--;) if (m_zones[i].id == id) { auto const z = m_zones[i]; press(z.at.origin + CCPoint{z.at.size.width * part.x, z.at.size.height * part.y}), release(); return true; }
        return false;
    }
    void testDrag(std::vector<Vec> const& points) { if (std::exchange(m_build, false)) build(); press(toScreen(points[0])); for (auto p : points) drag(toScreen(p)); release(); }
    Document& testDocument() { return m_doc; }
    Canvas& testCanvas() { return m_canvas; }
    CCPoint testCorner() { return m_corner; }
    bool testImport(std::filesystem::path const& p) { return import(p); }
    void testKey(enumKeyCodes key, bool ctrl) { pressKey(key, ctrl, false); }
    void testMouse(std::optional<CCPoint> at) { s_mouse = at; }
    size_t testPieces() { counted(); return m_pieces.size(); }
    CCPoint testWhere(std::string const& id) { if (std::exchange(m_build, false)) build(); for (auto& z : m_zones) if (z.id == id) return {z.at.getMidX(), z.at.getMidY()}; return {}; }
#endif

private:
    bool init() override {
        if (!CCLayer::init()) return false;
        setID("studio"_spr);
        s_open = this;
        auto const win = screen();
        m_zoomBefore = objects()->getScale(), m_cameraBefore = objects()->getPosition();
        m_ui->deselectAll();
        m_ui->setVisible(false);

        m_dim = CCLayerColor::create({12, 11, 16, 0}, win.width, win.height);
        addChild(m_dim);
        m_shade = CCDrawNode::create(), m_shade->m_bUseArea = false;
        addChild(m_shade);
        m_world = CCNode::create();
        addChild(m_world);
        m_picture = CCSprite::create();
        m_picture->setAnchorPoint({0, 1});
        m_world->addChild(m_picture);
        m_over = CCDrawNode::create(), m_over->m_bUseArea = false;
        addChild(m_over);
        m_chrome = CCNode::create();
        addChild(m_chrome, 1);
        m_glow = look::rounded({10, 10}, kWhite, 3, 0), m_drop = look::rounded({kRight - 12, 2}, kAccent, 1);
        m_chipBack = look::rounded({10, 12}, kDark, 4, 235), m_chip = look::text("", 6, kWhite, true);
        for (auto n : std::initializer_list<CCNode*>{m_glow, m_drop, m_chipBack, m_chip}) addChild(n, 2);

        std::optional<Document> last;
        if (auto data = geode::utils::file::readString(be::utf8(lastFile()))) last = file::read(data.unwrap());
        m_doc = last ? std::move(*last) : Document::fresh(480, 270, 1);
        begin();
        setTouchEnabled(true);
        scheduleUpdate();
        listen();
        return true;
    }
    void onExit() override {
        // what was drawn is never lost
        if (auto r = geode::utils::file::writeString(be::utf8(lastFile()), file::write(m_doc)); r.isErr()) log::error("could not save the drawing: {}", r.unwrapErr());
        if (s_open == this) s_open = nullptr;
        CCLayer::onExit();
    }
    void shut() {
        m_ui->setVisible(true);
        if (m_restore) m_ui->updateZoom(m_zoomBefore), objects()->setPosition(m_cameraBefore);
        m_ui->updateSlider();
        removeFromParent();
    }
    // a document that was just made or opened
    void begin() {
        auto const middle = objects()->convertToNodeSpace(CCPoint{area().getMidX(), area().getMidY()});
        auto grid = [](float v) { return std::round(v / 30) * 30; };
        m_corner = CCPoint{grid(middle.x - m_doc.w * m_doc.unit / 2), grid(middle.y + m_doc.h * m_doc.unit / 2)};
        m_corner.y = std::max(m_corner.y, 90 + m_doc.h * m_doc.unit); // not in the ground
        m_history = {m_doc}, m_now = 0, m_shape = -1, m_path.clear();
        refresh();
        fit();
    }
    void fit() {
        auto const in = area();
        m_ui->updateZoom(std::clamp(std::min((in.size.width - 16) / (m_doc.w * m_doc.unit), (in.size.height - 16) / (m_doc.h * m_doc.unit)), .05f, 8.f));
        objects()->setPosition(objects()->getPosition() + CCPoint{in.getMidX(), in.getMidY()} - toScreen({m_doc.w / 2.f, m_doc.h / 2.f}));
    }
    void zoomBy(float by, CCPoint at) { // what is at `at` stays there
        auto const keep = objects()->convertToNodeSpace(at);
        m_ui->updateZoom(std::clamp(objects()->getScale() * by, .05f, 20.f));
        objects()->setPosition(objects()->getPosition() + at - objects()->convertToWorldSpace(keep));
    }

    // == the picture

    void upload(Box b) {
        auto const& from = m_canvas.shown;
        auto tex = m_picture->getTexture();
        if (!tex || static_cast<int>(tex->getPixelsWide()) != from.w || static_cast<int>(tex->getPixelsHigh()) != from.h) {
            tex = new CCTexture2D();
            tex->initWithData(from.px.data(), kCCTexture2DPixelFormat_RGBA8888, from.w, from.h, {static_cast<float>(from.w), static_cast<float>(from.h)});
            tex->setAliasTexParameters();
            m_picture->setTexture(tex);
            tex->release();
            m_picture->setBlendFunc({GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA});
            auto const f = CCDirector::get()->getContentScaleFactor();
            m_picture->setTextureRect({0, 0, from.w / f, from.h / f});
            m_picture->setScale(f);
            return;
        }
        if (b.empty()) return;
        std::vector<Color> part;
        part.reserve(static_cast<size_t>(b.x1 - b.x0) * (b.y1 - b.y0));
        for (int y = b.y0; y < b.y1; y++) part.insert(part.end(), &from.px[static_cast<size_t>(y) * from.w + b.x0], &from.px[static_cast<size_t>(y) * from.w + b.x0] + (b.x1 - b.x0));
        ccGLBindTexture2D(tex->getName());
        glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
        glTexSubImage2D(GL_TEXTURE_2D, 0, b.x0, b.y0, b.x1 - b.x0, b.y1 - b.y0, GL_RGBA, GL_UNSIGNED_BYTE, part.data());
    }
    void redraw(Box b) { upload(m_canvas.compose(m_doc, b)); m_count = true; }
    void redrawLayer(int layer) { m_canvas.forget(layer), redraw({0, 0, m_doc.w, m_doc.h}); } // after its shapes or place changed
    void refresh() { m_canvas.forget(), m_thumbs.clear(), redraw({0, 0, m_doc.w, m_doc.h}), m_empty = content(m_canvas.shown).empty(), m_build = true; }

    void commit() {
        m_history.resize(m_now + 1);
        m_history.push_back(m_doc);
        if (m_history.size() > 60) m_history.erase(m_history.begin());
        m_now = static_cast<int>(m_history.size()) - 1;
        refresh();
    }
    void step(int by) {
        if (m_panel != Panel::None) return;
        if (!m_path.empty() && by < 0) { m_path.pop_back(); return; }
        int const to = m_now + by;
        if (to < 0 || to >= static_cast<int>(m_history.size())) return;
        m_now = to, m_doc = m_history[to], m_shape = -1;
        refresh();
    }
    void cancel() { m_doc = m_history[m_now], refresh(); }

    Layer* usable() { // the chosen layer, when it can be changed
        auto l = m_doc.layer();
        if (!l) return nullptr;
        if (l->locked) return say("This layer is locked"), nullptr;
        if (!l->visible) return say("This layer is hidden"), nullptr;
        return l;
    }
    std::string nextName(bool vector) const {
        int n = 1;
        for (auto& l : m_doc.layers) n += l.vector == vector;
        return fmt::format("{} {}", vector ? "Shapes" : "Layer", n);
    }
    // shapes always stay shapes. when a layer of pixels is chosen they get their own one above it
    void addShape(Shape s) {
        if (!m_doc.layer() || !m_doc.layer()->vector || m_doc.layer()->locked || !m_doc.layer()->visible) m_doc.add(nextName(true), true);
        m_doc.layer()->shapes.push_back(std::move(s));
        m_shape = static_cast<int>(m_doc.layer()->shapes.size()) - 1;
        used(color(0)), commit();
    }
    static void used(Color c) { // for the row of colors that were used last
        c.a = 255;
        auto& all = s_o.recent;
        std::erase(all, c), all.insert(all.begin(), c);
        if (all.size() > 8) all.pop_back();
    }
    Shape styled(Shape s) const {
        s.filled = s_o.fill || !s_o.outline, s.stroked = s_o.outline;
        s.fill = color(0), s.stroke = s_o.fill ? color(1) : color(0), s.width = s_o.width;
        return s;
    }

    // == what gets moved, a shape or a whole layer

    Shape* chosen() { auto l = m_doc.layer(); return l && l->vector && m_shape >= 0 && m_shape < static_cast<int>(l->shapes.size()) ? &l->shapes[m_shape] : nullptr; }
    struct Frame { Vec lo, hi; Affine at; };
    std::optional<Frame> frame() {
        auto l = m_doc.layer();
        if (!l || !l->visible) return {};
        if (auto s = chosen()) {
            if (s->kind != Shape::Path) return Frame{{-.5f, -.5f}, {.5f, .5f}, s->at};
            Vec lo{1e9f, 1e9f}, hi{-1e9f, -1e9f};
            for (auto& loop : s->loops) for (auto p : loop) lo = {std::min(lo.x, p.x), std::min(lo.y, p.y)}, hi = {std::max(hi.x, p.x), std::max(hi.y, p.y)};
            return Frame{lo, hi, s->at};
        }
        if (l->vector) { // nothing chosen on it, so all of them together
            auto const& all = m_grab >= 0 ? m_shapesBefore : l->shapes;
            static std::tuple<Shape const*, size_t, int, Document const*> known{};
            static Frame box;
            if (all.empty()) return {};
            if (std::tuple const now{all.data(), all.size(), m_now, &m_doc}; known != now || m_grab < 0) {
                known = now, box.lo = {1e9f, 1e9f}, box.hi = {-1e9f, -1e9f};
                for (auto& s : all) for (auto& loop : s.outline()) for (auto p : loop) box.lo = {std::min(box.lo.x, p.x), std::min(box.lo.y, p.y)}, box.hi = {std::max(box.hi.x, p.x), std::max(box.hi.y, p.y)};
            }
            box.at = m_grab >= 0 ? m_together : Affine{};
            return box;
        }
        if (!l->image) return {};
        static std::pair<std::shared_ptr<Image const>, Box> known; // looking for it takes a moment
        if (known.first != l->image) known = {l->image, content(*l->image)};
        auto const b = known.second;
        if (b.empty()) return {};
        return Frame{{static_cast<float>(b.x0), static_cast<float>(b.y0)}, {static_cast<float>(b.x1), static_cast<float>(b.y1)}, l->place};
    }
    static std::array<Vec, 8> handles(Frame const& f) {
        Vec const m = (f.lo + f.hi) * .5f;
        return {f.lo, {m.x, f.lo.y}, {f.hi.x, f.lo.y}, {f.hi.x, m.y}, f.hi, {m.x, f.hi.y}, {f.lo.x, f.hi.y}, {f.lo.x, m.y}};
    }
    CCPoint turnHandle(Frame const& f) const {
        auto const h = handles(f);
        auto const middle = toScreen(f.at((f.lo + f.hi) * .5f)), top = toScreen(f.at(h[1]));
        auto const d = top - middle;
        float const l = std::max(d.getLength(), .01f);
        return top + d * (14 / l);
    }
    // how far it is to the edges or the middle of the canvas when that is close
    Vec snap(Frame const& f) {
        Vec lo{1e9f, 1e9f}, hi{-1e9f, -1e9f};
        for (int i : {0, 2, 4, 6}) { Vec const p = f.at(handles(f)[i]); lo = {std::min(lo.x, p.x), std::min(lo.y, p.y)}, hi = {std::max(hi.x, p.x), std::max(hi.y, p.y)}; }
        auto closest = [&](float a, float b, float size, bool up) {
            float best = 4 / zoom(), by = 0, at = -1;
            for (float from : {a, (a + b) / 2, b}) for (float to : {0.f, size / 2, size}) if (std::abs(to - from) < best) best = std::abs(to - from), by = to - from, at = to;
            if (at >= 0) m_guides.emplace_back(up, at);
            return by;
        };
        return {closest(lo.x, hi.x, static_cast<float>(m_doc.w), true), closest(lo.y, hi.y, static_cast<float>(m_doc.h), false)};
    }
    void setPlace(Affine const& m) {
        auto l = m_doc.layer();
        if (auto s = chosen()) s->at = m;
        else if (l->vector) { m_together = m; for (size_t i = 0; i < l->shapes.size(); i++) l->shapes[i].at = m * m_shapesBefore[i].at; }
        else l->place = m;
        redrawLayer(m_doc.active);
    }
    // the chosen shape, or all of the layer
    void change(Affine const& m) {
        auto l = usable();
        if (!l) return;
        Vec middle{m_doc.w / 2.f, m_doc.h / 2.f};
        if (auto f = frame()) middle = f->at((f->lo + f->hi) * .5f);
        auto const all = Affine::around(middle, m);
        if (auto s = chosen()) s->at = all * s->at; else move(*l, all);
        commit();
    }
    bool pick(Vec at) { // the topmost thing there
        float const reach = 4 / zoom();
        for (int i = static_cast<int>(m_doc.layers.size()) - 1; i >= 0; i--) {
            auto& l = m_doc.layers[i];
            if (!l.visible || l.locked) continue;
            if (!l.vector) {
                if (m_canvas.look(m_doc, i).get(static_cast<int>(std::floor(at.x)), static_cast<int>(std::floor(at.y))).a < 8) continue;
                m_doc.active = i, m_shape = -1;
                return true;
            }
            for (int k = static_cast<int>(l.shapes.size()) - 1; k >= 0; k--) if (hit(l.shapes[k], at, reach)) { m_doc.active = i, m_shape = k; return true; }
        }
        return false;
    }

    // == the mouse

    void registerWithTouchDispatcher() override { CCTouchDispatcher::get()->addTargetedDelegate(this, -600, true); }
    bool ccTouchBegan(CCTouch* t, CCEvent*) override { press(t->getLocation()); return true; }
    void ccTouchMoved(CCTouch* t, CCEvent*) override { drag(t->getLocation()); }
    void ccTouchEnded(CCTouch*, CCEvent*) override { release(); }
    void ccTouchCancelled(CCTouch*, CCEvent*) override { release(); }

    void press(CCPoint at) {
        m_hoverTime = 0;
        if (m_rename >= 0) m_rename = -1, m_build = true;
        for (size_t i = m_zones.size(); i--;) if (m_zones[i].at.containsPoint(at)) {
            m_held = m_zones[i];
            if (m_held->down) m_held->down(at - m_held->at.origin);
            return;
        }
        if (m_space || s_o.tool == Tool::Hand) { m_pan = at; return; }
        m_pressed = true;
        m_from = m_to = toCanvas(at);
        pressTool(at);
    }
    void drag(CCPoint at) {
        if (m_held) { if (m_held->drag) m_held->drag(at - m_held->at.origin); return; }
        if (m_pan) { objects()->setPosition(objects()->getPosition() + at - *m_pan), m_pan = at; return; }
        if (m_pressed) m_to = toCanvas(at), dragTool();
    }
    void release() {
        if (m_held) { auto const up = std::move(m_held->up); m_held.reset(); if (up) up(); return; }
        if (std::exchange(m_pan, std::nullopt)) return;
        if (std::exchange(m_pressed, false)) releaseTool();
        m_guides.clear();
    }

    void pressTool(CCPoint at) {
        int const x = static_cast<int>(std::floor(m_from.x)), y = static_cast<int>(std::floor(m_from.y));
        switch (s_o.tool) {
            case Tool::Move: {
                m_grab = -1;
                if (auto f = frame(); f && !m_doc.layer()->locked) {
                    if (ccpDistance(at, turnHandle(*f)) < 7) m_grab = 8;
                    else for (int i = 0; i < 8; i++) if (ccpDistance(at, toScreen(f->at(handles(*f)[i]))) < 6) m_grab = i;
                }
                if (auto l = m_doc.layer(); m_grab < 0 && l->vector && !l->locked && !chosen()) if (auto f = frame(); f && m_from.x >= f->lo.x && m_from.x <= f->hi.x && m_from.y >= f->lo.y && m_from.y <= f->hi.y) m_grab = 9;
                if (m_grab < 0) {
                    int const was = m_doc.active;
                    if (!pick(m_from)) { m_shape = -1, m_build = true; break; }
                    m_grab = 9, m_build |= was != m_doc.active;
                }
                if (m_grab >= 0) m_shapesBefore = m_doc.layer()->shapes, m_together = {};
                if (auto f = frame()) m_start = f->at; else m_grab = -1;
                break;
            }
            case Tool::Brush: case Tool::Eraser: {
                auto l = usable();
                if (!l) { m_pressed = false; break; }
                if (l->vector) { m_points = {m_from}; if (s_o.tool == Tool::Eraser) m_shapesBefore = l->shapes, eraseShapes(); break; }
                bool const moved = !flat(*l, m_doc);
                auto& on = paintable(m_doc, *l);
                if (moved) m_canvas.forget(m_doc.active);
                m_stroke.emplace(on, Brush{s_o.size, s_o.hardness, s_o.opacity * (s_o.tool == Tool::Brush ? s_o.alpha[s_o.picked] : 1), toColor(s_o.color[s_o.picked]), s_o.tool == Tool::Eraser, s_o.mirror});
                redraw(m_stroke->to(m_from));
                break;
            }
            case Tool::Bucket: case Tool::Wand: {
                auto l = usable();
                if (!l) break;
                if (l->vector) {
                    if (!pick(m_from) || !chosen()) break;
                    if (s_o.tool == Tool::Wand) m_doc.layer()->shapes.erase(m_doc.layer()->shapes.begin() + m_shape), m_shape = -1;
                    else if (auto s = chosen(); s->filled) s->fill = color(); else s->stroke = color();
                    commit();
                    break;
                }
                if (x < 0 || y < 0 || x >= m_doc.w || y >= m_doc.h) break;
                if (fill(paintable(m_doc, *l), x, y, s_o.tool == Tool::Wand ? std::nullopt : std::optional(color()), static_cast<int>(s_o.tolerance * 255))) commit();
                break;
            }
            case Tool::Dropper: take(m_from); break;
            case Tool::Pen:
                if (m_path.size() > 2 && ccpDistance(at, toScreen(m_path[0].at)) < 7) { finishPath(true); break; }
                m_path.push_back({m_from, {}}), m_bending = true, m_build = true;
                break;
            case Tool::Text: {
                auto const& all = fonts();
                if (all.empty()) break;
                auto s = textShape(s_o.text, all[font()], s_o.bold, s_o.italic, s_o.textSize);
                if (!s) { say("This font can't write that"); break; }
                auto made = styled(std::move(*s));
                float left = 0; // it starts where you click
                for (auto& l : made.loops) for (auto p : l) left = std::min(left, p.x);
                made.at = Affine::move(m_from - Vec{left, 0});
                addShape(std::move(made));
                setTool(Tool::Move);
                break;
            }
            default: break;
        }
    }
    void dragTool() {
        switch (s_o.tool) {
            case Tool::Move: {
                if (m_grab < 0) break;
                if (m_grab == 9) {
                    Vec d = m_to - m_from;
                    if (shift()) (std::abs(d.x) > std::abs(d.y) ? d.y : d.x) = 0;
                    m_guides.clear();
                    if (auto f = frame(); f && !shift() && !CCKeyboardDispatcher::get()->getControlKeyPressed()) { f->at = Affine::move(d) * m_start, d = d + snap(*f); }
                    setPlace(Affine::move(d) * m_start);
                    break;
                }
                auto f = frame();
                if (!f) break;
                f->at = m_start;
                if (m_grab == 8) {
                    Vec const middle = m_start((f->lo + f->hi) * .5f), a = m_from - middle, b = m_to - middle;
                    float by = std::atan2(cross(a, b), dot(a, b));
                    if (shift()) by = std::round(by / (kPi / 12)) * (kPi / 12);
                    setPlace(Affine::around(middle, Affine::turn(by)) * m_start);
                    break;
                }
                auto const back = m_start.inverse();
                if (!back) break;
                auto const all = handles(*f);
                Vec const grabbed = all[m_grab], fixed = all[(m_grab + 4) % 8], now = (*back)(m_to) - fixed, was = grabbed - fixed;
                auto part = [](float a, float b) { float const v = std::abs(b) > 1e-6f ? a / b : 1; return std::abs(v) < .01f ? std::copysign(.01f, v) : v; };
                float sx = part(now.x, was.x), sy = part(now.y, was.y);
                if (m_grab % 2 == 0 && !shift()) { float const s = (std::abs(sx) + std::abs(sy)) / 2; sx = std::copysign(s, sx), sy = std::copysign(s, sy); }
                setPlace(m_start * Affine::around(fixed, Affine::scale(sx, sy)));
                break;
            }
            case Tool::Brush: case Tool::Eraser:
                if (m_stroke) redraw(m_stroke->to(m_to));
                else if (!m_points.empty() && distance(m_points.back(), m_to) * zoom() > 1) { m_points.push_back(m_to); if (s_o.tool == Tool::Eraser) eraseShapes(); }
                break;
            case Tool::Dropper: take(m_to); break;
            case Tool::Pen: if (m_bending && !m_path.empty() && distance(m_from, m_to) * zoom() > 3) m_path.back().out = m_to - m_from; break;
            case Tool::Rect: case Tool::Ellipse: case Tool::Star: if (shift()) { Vec const d = m_to - m_from; float const s = std::max(std::abs(d.x), std::abs(d.y)); m_to = m_from + Vec{std::copysign(s, d.x), std::copysign(s, d.y)}; } break;
            case Tool::Line: if (shift()) { Vec const d = m_to - m_from; float const a = std::round(std::atan2(d.y, d.x) / (kPi / 4)) * (kPi / 4); m_to = m_from + Vec{std::cos(a), std::sin(a)} * length(d); } break;
            default: break;
        }
    }
    void releaseTool() {
        switch (s_o.tool) {
            case Tool::Move:
                if (std::exchange(m_grab, -1) < 0) break;
                if (!(m_from == m_to)) commit();
                else if (!chosen()) pick(m_from), m_build = true; // only a click: the one below the mouse
                break;
            case Tool::Brush: case Tool::Eraser:
                if (std::exchange(m_stroke, std::nullopt)) { if (s_o.tool == Tool::Brush) used(color()); commit(); break; }
                if (s_o.tool == Tool::Eraser) { if (m_doc.layer() && m_doc.layer()->shapes.size() != m_shapesBefore.size()) commit(); }
                else if (!m_points.empty()) {
                    Shape s;
                    s.closed = s.filled = false, s.stroked = true, s.stroke = color(), s.stroke.a = static_cast<uint8_t>(s.stroke.a * s_o.opacity), s.width = s_o.size;
                    s.loops = {simpler(m_points, std::max(.4f, .8f / zoom()))};
                    auto l = m_doc.layer();
                    if (s_o.mirror) { Shape other = s; other.at = {-1, 0, 0, 1, static_cast<float>(m_doc.w), 0}; l->shapes.push_back(other); }
                    l->shapes.push_back(s), m_shape = -1;
                    commit();
                }
                m_points.clear();
                break;
            case Tool::Rect: case Tool::Ellipse: case Tool::Star: case Tool::Line: if (distance(m_from, m_to) * zoom() > 2) addShape(dragged()); break;
            case Tool::Gradient: {
                auto l = usable();
                if (!l || distance(m_from, m_to) * zoom() < 2) break;
                if (l->vector) { say("A gradient needs a layer of pixels"); break; }
                gradient(paintable(m_doc, *l), m_from, m_to, color(0), color(1), s_o.round);
                commit();
                break;
            }
            case Tool::Pen: m_bending = false; break;
            default: break;
        }
    }
    Shape dragged() const { // the one between where it was pressed and where the mouse is
        Shape s;
        if (s_o.tool == Tool::Line) {
            s.closed = s.filled = false, s.stroked = true, s.stroke = color(), s.width = s_o.width, s.loops = {{m_from, m_to}};
            return s;
        }
        if (s_o.tool == Tool::Star) s = regular(s_o.corners, s_o.inner); else s.kind = s_o.tool == Tool::Rect ? Shape::Rect : Shape::Ellipse;
        Vec const d = m_to - m_from;
        auto wide = [](float v) { return std::max(std::abs(v), .5f); };
        s.at = Affine::move((m_from + m_to) * .5f) * Affine::scale(wide(d.x), wide(d.y));
        return styled(s);
    }
    void eraseShapes() {
        auto l = m_doc.layer();
        auto const n = std::erase_if(l->shapes, [&](Shape const& s) { return hit(s, m_points.back(), s_o.size / 2); });
        if (n) m_shape = -1, redrawLayer(m_doc.active);
    }
    Loop pathLoop(bool closed) const {
        if (m_path.empty()) return {};
        Loop l{m_path[0].at};
        for (size_t i = 1; i < m_path.size() + closed; i++) {
            auto const &a = m_path[i - 1], &b = m_path[i % m_path.size()];
            if (a.out == Vec{} && b.out == Vec{}) l.push_back(b.at); else curve(l, a.at + a.out, b.at - b.out, b.at, zoom());
        }
        if (closed) l.pop_back();
        return l;
    }
    void finishPath(bool closed) {
        if (m_path.size() > 1) {
            Shape s;
            s.loops = {pathLoop(closed)};
            if (closed) s = styled(s);
            else s.closed = s.filled = false, s.stroked = true, s.stroke = color(0), s.width = s_o.width;
            m_path.clear();
            addShape(std::move(s));
        }
        m_path.clear();
    }
    void take(Vec at) {
        Color const c = m_canvas.shown.get(static_cast<int>(std::floor(at.x)), static_cast<int>(std::floor(at.y)));
        if (c.a) s_o.color[s_o.picked] = toHsv(c), m_build = true;
    }

    // == keys and the wheel

    void listen() {
        addEventListener(KeyboardInputEvent(), [this](KeyboardInputData& d) {
            bool const down = d.action != KeyboardInputData::Action::Release;
            if (d.key == KEY_Space) m_space = down;
            if (d.key == KEY_LeftShift || d.key == KEY_RightShift || d.key == KEY_Shift) m_shift = down;
            // typing
            if (auto input = CCIMEDispatcher::sharedDispatcher(); input->hasDelegate()) return ListenerResult::Propagate;
            for (auto& k : Mod::get()->getSettingValue<std::vector<Keybind>>("keybind-studio")) if (k.key == d.key && k.modifiers == d.modifiers) return ListenerResult::Propagate;
            if (d.key == KEY_LeftShift || d.key == KEY_RightShift || d.key == KEY_Shift || d.key == KEY_Control || d.key == KEY_LeftControl || d.key == KEY_RightContol || d.key == KEY_Alt) return ListenerResult::Propagate;
            if (down) pressKey(d.key, (d.modifiers & KeyboardModifier::Control) == KeyboardModifier::Control, (d.modifiers & KeyboardModifier::Shift) == KeyboardModifier::Shift);
            return ListenerResult::Stop;
        }, -1000);
        addEventListener(MouseInputEvent(), [this](MouseInputData& d) {
            if (d.button == MouseInputData::Button::Left) return ListenerResult::Propagate;
            auto const at = mouse();
            bool const down = d.action == MouseInputData::Action::Press;
            if (d.button == MouseInputData::Button::Middle) m_pan = down ? std::optional(at) : std::nullopt;
            else if (d.button == MouseInputData::Button::Right && down && !over(at)) take(toCanvas(at));
            return ListenerResult::Stop;
        }, -1000);
        addEventListener(ScrollWheelEvent(), [this](double, double y) {
            auto const at = mouse();
            float const by = y > 0 ? 1.f : -1.f;
            if (m_panel == Panel::Fonts) m_fontScroll += 3 * by, m_build = true;
            else if (over(at)) { if (at.x > area().getMaxX()) m_scroll += by, m_build = true; }
            else zoomBy(y > 0 ? 1 / 1.12f : 1.12f, at);
            return ListenerResult::Stop;
        }, -1000);
    }
#ifdef GEOSTUDIO_SELFTEST
    static inline std::optional<CCPoint> s_mouse;
#endif
    static CCPoint mouse() {
#ifdef GEOSTUDIO_SELFTEST
        if (s_mouse) return *s_mouse;
#endif
        auto gl = CCEGLView::get();
        auto const m = gl->getMousePosition() / gl->getFrameSize();
        return CCPoint{m.x, 1 - m.y} * screen();
    }
    bool over(CCPoint at) const { return std::any_of(m_zones.begin(), m_zones.end(), [&](auto& z) { return z.at.containsPoint(at); }); }
    void setTool(Tool t) { if (!m_path.empty()) finishPath(false); s_o.tool = t, m_build = true; }

    void pressKey(enumKeyCodes key, bool ctrl, bool withShift) {
        if (m_pressed && key != KEY_Escape) return; // not in the middle of a line
        if (ctrl) switch (key) {
            case KEY_Z: return step(withShift ? 1 : -1);
            case KEY_Y: return step(1);
            case KEY_S: return save();
            case KEY_O: return open();
            case KEY_V: return paste();
            case KEY_J: case KEY_D: return duplicate();
            case KEY_Zero: case KEY_NumPad0: return fit();
            case KEY_Enter: return openPanel(Panel::Place);
            default: return;
        }
        if (m_panel != Panel::None) { if (key == KEY_Escape || key == KEY_F1) closePanel(false); else if (key == KEY_Enter) closePanel(true); return; }
        float const by = withShift ? 10.f : 1.f;
        switch (key) {
            case KEY_Escape: if (!m_path.empty()) m_path.clear(); else if (m_shape >= 0) m_shape = -1; else leave(); return;
            case KEY_Enter: case KEY_NumEnter: return finishPath(false);
            case KEY_Backspace: if (!m_path.empty()) { m_path.pop_back(); return; } [[fallthrough]];
            case KEY_Delete: return erase();
            case KEY_F1: return openPanel(Panel::Help);
            case KEY_X: std::swap(s_o.color[0], s_o.color[1]), std::swap(s_o.alpha[0], s_o.alpha[1]), m_build = true; return;
            case KEY_OEM4: s_o.size = std::max(1.f, std::floor(s_o.size / 1.15f)), m_build = true; return;
            case KEY_OEM6: s_o.size = std::min(200.f, std::ceil(s_o.size * 1.15f)), m_build = true; return;
            case KEY_Left: case KEY_ArrowLeft: return nudge({-by, 0});
            case KEY_Right: case KEY_ArrowRight: return nudge({by, 0});
            case KEY_Up: case KEY_ArrowUp: return nudge({0, -by});
            case KEY_Down: case KEY_ArrowDown: return nudge({0, by});
            default: break;
        }
        for (size_t i = 0; i < std::size(kTools); i++) if (kTools[i].key == key) return setTool(static_cast<Tool>(i));
    }
    void nudge(Vec by) {
        if (!usable()) return;
        if (auto s = chosen()) s->at = Affine::move(by) * s->at; else move(*m_doc.layer(), Affine::move(by));
        commit();
    }
    void erase() { // the shape, or what is on the layer
        auto l = usable();
        if (!l) return;
        if (chosen()) l->shapes.erase(l->shapes.begin() + m_shape), m_shape = -1;
        else if (l->vector) l->shapes.clear();
        else l->image = std::make_shared<Image>(m_doc.w, m_doc.h), l->place = {};
        commit();
    }

    // == layers

    void duplicate() {
        auto l = m_doc.layer();
        if (!l) return;
        if (chosen() && !l->locked) {
            Shape s = *chosen();
            s.at = Affine::move({8, 8}) * s.at;
            l->shapes.insert(l->shapes.begin() + m_shape + 1, s), m_shape++;
        } else {
            Layer copy = *l;
            copy.name += " copy";
            m_doc.layers.insert(m_doc.layers.begin() + m_doc.active + 1, std::move(copy)), m_doc.active++;
        }
        commit();
    }
    void raise(int by) { // a shape in its layer, or the layer
        if (auto s = chosen(); s && !m_doc.layer()->locked) {
            auto& all = m_doc.layer()->shapes;
            int const to = m_shape + by;
            if (to < 0 || to >= static_cast<int>(all.size())) return;
            std::swap(all[m_shape], all[to]), m_shape = to;
        } else {
            int const to = m_doc.active + by;
            if (to < 0 || to >= static_cast<int>(m_doc.layers.size())) return;
            std::swap(m_doc.layers[m_doc.active], m_doc.layers[to]), m_doc.active = to;
        }
        commit();
    }
    void mergeDown() {
        int const i = m_doc.active;
        if (i < 1) return say("There is no layer below it");
        auto &top = m_doc.layers[i], &below = m_doc.layers[i - 1];
        if (top.locked || below.locked) return say("One of the two is locked");
        if (top.vector && below.vector && top.opacity == below.opacity) below.shapes.insert(below.shapes.end(), top.shapes.begin(), top.shapes.end());
        else {
            auto both = std::make_shared<Image>(m_doc.w, m_doc.h);
            for (auto l : {&below, &top}) if (l->visible) studio::draw(*both, *l, {0, 0, m_doc.w, m_doc.h}, l->opacity);
            below.image = both, below.place = {}, below.vector = false, below.shapes.clear(), below.opacity = 1, below.visible = true;
        }
        m_doc.layers.erase(m_doc.layers.begin() + i), m_doc.active = i - 1, m_shape = -1;
        commit();
    }
    void removeLayer() {
        if (m_doc.layers.size() < 2) { erase(); return; }
        if (m_doc.layer()->locked) return say("This layer is locked");
        m_doc.layers.erase(m_doc.layers.begin() + m_doc.active), m_doc.active = std::max(0, m_doc.active - 1), m_shape = -1;
        commit();
    }

    // == files

    static geode::utils::file::FilePickOptions only(std::string name, StringSet ends) {
        geode::utils::file::FilePickOptions o;
        o.filters.push_back({std::move(name), std::move(ends)});
        return o;
    }
    template <class F> static void ask(geode::utils::file::PickMode mode, geode::utils::file::FilePickOptions options, F f) {
        async::spawn(geode::utils::file::pick(mode, std::move(options)), [f](geode::utils::file::PickResult r) {
            if (!s_open) return; // it was closed in the meantime
            if (r.isErr()) return say("Could not open the window for files", NotificationIcon::Error);
            if (auto const path = r.unwrap()) f(s_open, be::stdPath(*path));
        });
    }
    void save() {
        auto o = only("Geostudio", {"*.geostudio"});
        o.defaultPath = Mod::get()->getSaveDir() / "drawing.geostudio";
        ask(geode::utils::file::PickMode::SaveFile, o, [](Window* w, std::filesystem::path path) {
            if (path.extension() != ".geostudio") path += ".geostudio";
            auto const r = geode::utils::file::writeString(be::utf8(path), file::write(w->m_doc));
            r.isOk() ? say("Saved", NotificationIcon::Success) : say("Could not save: " + r.unwrapErr().toString(), NotificationIcon::Error);
        });
    }
    void open() {
        ask(geode::utils::file::PickMode::OpenFile, only("Geostudio", {"*.geostudio"}), [](Window* w, std::filesystem::path path) {
            auto data = geode::utils::file::readString(be::utf8(path));
            auto doc = data.isOk() ? file::read(data.unwrap()) : std::nullopt;
            if (!doc) return say("This is not a drawing of the Studio", NotificationIcon::Error);
            w->m_doc = std::move(*doc);
            w->begin();
        });
    }
    void askPicture() {
        ask(geode::utils::file::PickMode::OpenFile, only("Pictures and vectors", {"*.png", "*.jpg", "*.jpeg", "*.webp", "*.gif", "*.bmp", "*.jxl", "*.svg"}), [](Window* w, std::filesystem::path path) { w->import(path); });
    }
    void paste() {
        auto i = pictureFromClipboard();
        if (!i) return say("There is no picture in the clipboard");
        addPicture(std::move(*i), "Pasted");
    }
    bool import(std::filesystem::path const& path) {
        auto const name = be::utf8(path.stem());
        auto bad = [] { say("Could not read this picture", NotificationIcon::Error); return false; };
        if (string::toLower(be::utf8(path.extension())) == ".svg") {
            auto text = geode::utils::file::readString(be::utf8(path));
            if (text.isErr()) return bad();
            auto f = svg::read(text.unwrap());
            if (f.shapes.empty() || f.size.x <= 0 || f.size.y <= 0) return bad();
            float const fits = std::min(m_doc.w / f.size.x, m_doc.h / f.size.y);
            auto const at = Affine::move({m_doc.w / 2.f, m_doc.h / 2.f}) * Affine::scale(fits, fits) * Affine::move((f.from + f.size * .5f) * -1);
            auto& l = m_doc.add(name, true);
            for (auto& s : f.shapes) s.at = at * s.at, s.width *= fits;
            l.shapes = std::move(f.shapes), m_shape = -1;
            setTool(Tool::Move), commit();
            return true;
        }
        auto data = geode::utils::file::readBinary(be::utf8(path));
        if (data.isErr()) return bad();
        auto bytes = std::move(data.unwrap());
        Ref<CCImage> image = new CCImage();
        image->release();
        if (!image->initWithImageData(bytes.data(), static_cast<int>(bytes.size())) || !image->getData() || image->getBitsPerComponent() != 8) return bad();
        int const w = image->getWidth(), h = image->getHeight(), each = image->hasAlpha() ? 4 : 3;
        if (w < 1 || h < 1 || static_cast<size_t>(w) * h > 100'000'000) return bad();
        // every pixel of a huge one is too much
        int const by = (std::max(w, h) + kMostPixels - 1) / kMostPixels;
        Image out(std::max(1, w / by), std::max(1, h / by));
        for (int y = 0; y < out.h; y++) for (int x = 0; x < out.w; x++) {
            int sum[4] = {};
            for (int i = 0; i < by * by; i++) {
                auto p = image->getData() + (static_cast<size_t>(y * by + i / by) * w + x * by + i % by) * each;
                for (int c = 0; c < each; c++) sum[c] += p[c];
                if (each == 3) sum[3] += 255;
            }
            int const a = sum[3] / (by * by);
            auto f = [&](int v) { v /= by * by; return static_cast<uint8_t>(image->isPremultipliedAlpha() && a ? std::min(255, v * 255 / a) : v); };
            out.at(x, y) = {f(sum[0]), f(sum[1]), f(sum[2]), static_cast<uint8_t>(a)};
        }
        addPicture(std::move(out), name);
        return true;
    }
    void addPicture(Image i, std::string const& name) {
        float const fits = std::min(static_cast<float>(m_doc.w) / i.w, static_cast<float>(m_doc.h) / i.h);
        auto const place = Affine::move({(m_doc.w - i.w * fits) / 2, (m_doc.h - i.h * fits) / 2}) * Affine::scale(fits, fits);
        auto& l = m_doc.add(name, false);
        l.image = std::make_shared<Image>(std::move(i)), l.place = place, m_shape = -1;
        setTool(Tool::Move), commit();
    }

    // == windows in the window

    void openPanel(Panel p) {
        if (m_panel != Panel::None) { bool const same = m_panel == p; closePanel(false); if (same) return; }
        if (!m_path.empty()) finishPath(false);
        if (p == Panel::Adjust || p == Panel::Trace) if (!usable()) return;
        if (p == Panel::Trace) {
            if (m_doc.layer()->vector) return say("These are shapes already");
            m_doc.add(m_doc.layer()->name + " shapes", true), m_doc.layers[m_doc.active - 1].visible = false;
        }
        m_panel = p, m_adjust = {}, m_popped = m_time, m_build = true;
        preview();
    }
    void preview() {
        if (m_panel == Panel::Adjust) {
            auto const& from = m_history[m_now].layers[m_doc.active];
            auto& l = m_doc.layers[m_doc.active];
            if (from.vector) {
                l.shapes = from.shapes;
                for (auto& s : l.shapes) for (auto c : {&s.fill, &s.stroke}) *c = adjusted(Image(1, 1, *c), m_adjust).px[0];
            } else l.image = std::make_shared<Image>(adjusted(*from.image, m_adjust));
            redrawLayer(m_doc.active);
        }
        if (m_panel == Panel::Trace) {
            auto const in = fewer(m_canvas.look(m_doc, m_doc.active - 1), 1, m_trace.colors);
            m_doc.layer()->shapes = trace(in, 1, m_trace.smooth, m_trace.least);
            redrawLayer(m_doc.active);
        }
    }
    void closePanel(bool yes) {
        auto const was = std::exchange(m_panel, Panel::None);
        m_build = true;
        if (was == Panel::Adjust || was == Panel::Trace) yes ? commit() : cancel();
        if (was == Panel::New && yes) {
            int const detail = std::min({m_new.detail, kMostPixels / m_new.w, kMostPixels / m_new.h});
            m_doc = Document::fresh(m_new.w * detail, m_new.h * detail, 30.f / detail);
            begin();
        }
        if (was == Panel::Place && yes) put();
    }
    void counted() { // now, without waiting for the other thread
        if (!m_count && !m_counting) return;
        m_counting.reset(), m_count = false, m_pieces = pieces(m_doc, s_o.place.quality), m_channels = channelsOf(m_pieces);
    }
    void count(float dt) {
        if (m_counting && m_counting->done) {
            m_pieces = std::move(m_counting->found), m_channels = m_counting->channels, m_counting.reset();
            showCount();
        }
        // a brush still changes its picture while it paints
        if (!m_count || m_counting || m_pressed || (m_held && m_panel != Panel::Place)) { m_still = 0; return; }
        if ((m_still += dt) < .1f) return;
        m_count = false, m_counting = std::make_shared<Count>();
        std::thread([c = m_counting, doc = m_doc, quality = s_o.place.quality] { c->found = pieces(doc, quality), c->channels = channelsOf(c->found), c->done = true; }).detach();
    }
    static size_t most() { return static_cast<size_t>(Mod::get()->getSettingValue<int64_t>("studio-max-objects")); }
    void showCount() {
        if (m_panel == Panel::Place) m_build = true;
        if (m_objects) m_objects->setText(thousands(m_pieces.size()) + " objects"), m_objects->setColor(m_pieces.size() > most() ? kWarn : kText);
    }
    void put() {
        counted();
        if (m_pieces.empty()) return say("There is nothing to place yet");
        auto const most = Window::most();
        auto go = [] {
            if (!s_open) return;
            auto w = s_open;
            auto const p = place(w->m_ui->m_editorLayer, w->m_pieces, w->m_corner, w->m_doc.unit, s_o.place);
            if (!p.objects->count()) return say("There is no free color channel left", NotificationIcon::Error);
            w->m_ui->setVisible(true);
            w->m_ui->selectObjects(p.objects, true), w->m_ui->updateButtons();
            say(p.group > 0 ? fmt::format("{} objects, all in group {}", thousands(p.objects->count()), p.group) : thousands(p.objects->count()) + " objects", NotificationIcon::Success);
            w->m_restore = false, w->leave();
        };
        if (m_pieces.size() <= most) return go();
        createQuickPopup("Studio", fmt::format("This makes <cy>{} objects</c>. Your limit is {}.\nBigger pixels or fewer colors need less.", thousands(m_pieces.size()), thousands(most)), "Cancel", "Place them", [go](auto, bool yes) { if (yes) go(); });
    }

    // == parts of the window

    template <class T> T* put(T* node, CCPoint at) { node->setPosition(at), m_in->addChild(node); return node; }
    static CCPoint middle(CCRect r) { return {r.getMidX(), r.getMidY()}; }
    void box(CCRect r, ccColor3B c, GLubyte alpha = 255) { put(CCLayerColor::create({c.r, c.g, c.b, alpha}, r.size.width, r.size.height), r.origin); }
    NineSlice* rounded(CCRect r, ccColor3B c, float corner = 3, GLubyte alpha = 255) { return put(look::rounded(r.size, c, corner, alpha), middle(r)); }
    void corners(CCRect r, ccColor3B c, float corner) { put(slice("corners", r.size, c, 255, 6, corner), middle(r)); } // makes what is there round, `c` is what is around it
    void gradient2(CCRect r, ccColor4B from, ccColor4B to, CCPoint along) {
        auto g = CCLayerGradient::create(from, to, along);
        g->setContentSize(r.size), put(g, r.origin);
    }
    void card(CCRect r) {
        put(shadow(r.size), middle(r) - CCPoint{0, 2});
        rounded({r.origin.x - .5f, r.origin.y - .5f, r.size.width + 1, r.size.height + 1}, kLine, 6.5f), rounded(r, kCard, 6);
        zone(r, "", "");
    }
    Label* text(std::string const& s, CCPoint at, ccColor3B c = kText, float anchor = 0, float width = 200, float size = 6.4f, bool bold = false) {
        auto l = put(look::text(s, size, c, bold, width), at);
        l->setAnchorPoint({anchor, .5f});
        return l;
    }
    void icon(char const* name, CCPoint at, float size, ccColor3B c = kText) { put(look::icon(name, size, c), at); }
    void zone(CCRect at, std::string id, std::string tip, std::function<void(CCPoint)> down = {}, std::function<void(CCPoint)> drag = {}, std::function<void()> up = {}) { m_zones.push_back({at, std::move(id), std::move(tip), std::move(down), std::move(drag), std::move(up)}); }
    void button(CCRect at, char const* picture, std::string id, std::string tip, std::function<void()> f, bool on = false, bool can = true) {
        if (on) rounded(at, kAccent);
        icon(picture, middle(at), std::min(at.size.width, at.size.height) * .64f, on ? kWhite : can ? kText : kOff);
        zone(at, std::move(id), std::move(tip), [this, f](CCPoint) { f(), m_build = true; });
    }
    void textButton(CCRect at, std::string const& s, std::string tip, std::function<void()> f, bool on = false, char const* picture = nullptr) {
        rounded(at, on ? kAccent : kButton);
        auto l = text(s, middle(at) + CCPoint{picture ? 6.f : 0.f, 0}, on ? kWhite : kText, .5f, at.size.width - (picture ? 18 : 6), 6.2f, on);
        if (picture) icon(picture, {l->getPositionX() - l->getScaledContentWidth() / 2 - 7, at.getMidY()}, 8, on ? kWhite : kText);
        zone(at, s, std::move(tip), [this, f](CCPoint) { f(), m_build = true; });
    }
    // a bar that fills up with its name and value in it. `value` and what `set` gets go from 0 to 1
    void slider(CCRect at, std::string id, std::string const& shown, float value, std::function<void(float)> set, std::string tip = "", std::function<void()> done = {}) {
        float const w = at.size.width, full = w * std::clamp(value, 0.f, 1.f);
        rounded(at, kDark);
        if (full > 3) rounded({at.origin.x, at.origin.y, full, at.size.height}, kSoft, 3, 125);
        if (full > 3) rounded({at.origin.x + std::min(full, w - 1) - 2, at.origin.y + 2.5f, 1.4f, at.size.height - 5}, kWhite, .7f, 210);
        text(id, at.origin + CCPoint{5, at.size.height / 2}, kText, 0, w * .6f, 5.9f);
        text(shown, at.origin + CCPoint{w - 6, at.size.height / 2}, kWhite, 1, w * .4f, 5.9f, true);
        auto move = [this, w, set](CCPoint p) { set(std::clamp(p.x / w, 0.f, 1.f)), m_build = true; };
        zone(at, id, std::move(tip), move, move, std::move(done));
    }
    TextInput* input(CCRect at, std::string const& value, std::string const& hint, std::function<void(std::string const&)> f, int most = 200) {
        rounded(at, kField);
        auto in = TextInput::create(at.size, hint, "studio.fnt"_spr);
        in->hideBG(), in->setFontScale(.62f), in->setPlaceholderScale(.62f);
        in->setPadding({5, 0}), in->setAlignment(Label::Alignment::Left);
        in->setCommonFilter(CommonFilter::Any);
        in->setMaxCharCount(most);
        in->setString(value);
        in->setCallback([f](std::string const& s) { f(s); });
        put(in, middle(at));
        zone(at, hint, "");
        return in;
    }
    int font() { // the chosen one, a thick one at first because that looks best as objects
        auto const& all = fonts();
        if (s_o.font < 0) for (size_t i = 0; i < all.size(); i++) if (all[i] == "Arial Black" || (s_o.font < 0 && all[i] == "Arial")) s_o.font = static_cast<int>(i);
        return std::clamp(s_o.font, 0, std::max(0, static_cast<int>(all.size()) - 1));
    }

    void build() {
        m_chrome->removeAllChildren();
        m_zones.clear();
        m_position = m_zoomText = m_objects = nullptr, m_hint = m_pill = nullptr;
        for (auto& side : m_sides) m_chrome->addChild(side = CCNode::create());
        m_in = m_sides[Left], buildTools();
        m_in = m_sides[Right], buildColors(), buildLayers();
        m_in = m_sides[Low], buildHint(), buildLow();
        m_in = m_sides[Up], buildTop(), buildOptions();
        m_in = m_sides[Front];
        if (m_panel != Panel::None) buildPanel();
        slide();
        geode::cocos::handleTouchPriorityWith(m_chrome, -601, true);
    }
    // everything comes in from its side, and a panel pops up
    void slide() {
        auto ease = [](float t) { t = 1 - std::clamp(t, 0.f, 1.f); return 1 - t * t * t; };
        float const off = 1 - ease((m_time - m_opened) / .35f);
        m_sides[Up]->setPositionY(60 * off), m_sides[Left]->setPositionX(-60 * off), m_sides[Right]->setPositionX(140 * off), m_sides[Low]->setPositionY(-40 * off);
        float const size = .9f + .1f * ease((m_time - m_popped) / .16f);
        auto const at = CCPoint{screen().width / 2, screen().height / 2};
        m_sides[Front]->setScale(size), m_sides[Front]->setPosition(at * (1 - size));
    }
    void buildTop() {
        auto const win = screen();
        CCRect const all{kGap, win.height - kGap - kTop, win.width - 2 * kGap, kTop};
        card(all);
        float const y = all.getMaxY() - 11.5f;
        box({all.origin.x + 6, y - 11, all.size.width - 12, .5f}, kLine);
        icon("studio", {kGap + 13, y}, 15, kAccent);
        float x = kGap + 24 + text("Studio", {kGap + 24, y}, kWhite, 0, 60, 8.2f, true)->getScaledContentWidth() + 6;
        auto add = [&](char const* picture, std::string id, std::string tip, std::function<void()> f, bool can = true) { button({x, y - 8.5f, 17, 17}, picture, std::move(id), std::move(tip), std::move(f), false, can), x += 18; };
        auto gap = [&] { box({x + 2.5f, y - 5, .5f, 10}, kLine), x += 6; };
        gap();
        add("new", "New", "New canvas", [this] { openPanel(Panel::New); });
        add("open", "Open", "Open a drawing (Ctrl+O)", [this] { open(); });
        add("save", "Save", "Save the drawing (Ctrl+S)", [this] { save(); });
        gap();
        add("picture", "Picture", "Add a picture or an SVG from a file", [this] { askPicture(); });
        add("paste", "Paste", "Add the picture from the clipboard (Ctrl+V)", [this] { paste(); });
        gap();
        add("undo", "Undo", "Undo (Ctrl+Z)", [this] { step(-1); }, m_now > 0);
        add("redo", "Redo", "Redo (Ctrl+Y)", [this] { step(1); }, m_now + 1 < static_cast<int>(m_history.size()));
        gap();
        add("adjust", "Adjust", "Adjust colors\nBrightness, contrast, hue, blur and more", [this] { openPanel(Panel::Adjust); });
        add("vectors", "Trace", "Turn into shapes\nMakes smooth shapes out of the pixels of this layer", [this] { openPanel(Panel::Trace); });
        add("flip-x", "Flip", "Flip left and right", [this] { change(Affine::scale(-1, 1)); });
        add("flip-y", "Flip down", "Flip up and down", [this] { change(Affine::scale(1, -1)); });
        add("turn", "Turn", "Turn by 90 degrees", [this] { change(Affine::turn(kPi / 2)); });
        add("crop", "Crop", "Crop\nMakes the canvas as small as what is on it", [this] {
            auto const b = content(m_canvas.shown);
            if (b.empty()) return say("The canvas is empty");
            m_corner = m_corner + CCPoint{b.x0 * m_doc.unit, -b.y0 * m_doc.unit};
            crop(m_doc, b), commit();
        });
        float right = all.getMaxX() - 21;
        button({right, y - 8.5f, 17, 17}, "close", "Close", "Back to the editor (Esc)\nYour drawing stays", [this] { leave(); });
        button({right -= 18, y - 8.5f, 17, 17}, "help", "Help", "Keys and tips (F1)", [this] { openPanel(Panel::Help); });
        float const w = std::min(80.f, right - 5 - x);
        CCRect const place{right - 5 - w, y - 7.5f, w, 15};
        gradient2(place, {kAccent.r, kAccent.g, kAccent.b, 255}, {kSoft.r, kSoft.g, kSoft.b, 255}, {1, 0}), corners(place, kCard, 4);
        icon("place", {place.getMinX() + 10, y}, 9, kWhite);
        text("Place in level", {place.getMinX() + 18, y}, kWhite, 0, w - 22, 6.6f, true);
        zone(place, "Place in level", "Place in level (Ctrl+Enter)\nTurns the drawing into objects", [this](CCPoint) { openPanel(Panel::Place); });
    }
    void buildOptions() {
        auto const win = screen();
        float const h = 13, py = win.height - kGap - kTop + 2.7f, mid = py + h / 2;
        auto const& tool = kTools[static_cast<int>(s_o.tool)];
        icon(tool.icon, {kGap + 13, mid}, 9.5f, kAccent);
        float x = kGap + 24 + text(tool.name, {kGap + 24, mid}, kText, 0, 80, 6.6f, true)->getScaledContentWidth() + 9;
        auto slide = [&](char const* name, float& v, float lo, float hi, bool percent = false, float w = 74, bool curved = false) {
            float const part = (v - lo) / (hi - lo);
            slider({x, py, w, h}, name, percent ? fmt::format("{:.0f}%", v * 100) : shorter(v), curved ? std::sqrt(part) : part, [&v, lo, hi, percent, curved](float p) { float const now = lo + (hi - lo) * (curved ? p * p : p); v = percent ? std::round(now * 100) / 100 : std::round(now); });
            x += w + 4;
        };
        auto toggle = [&](char const* name, bool& v, char const* tip, float w = 40) { textButton({x, py, w, h}, name, tip, [&v] { v = !v; }, v), x += w + 4; };
        auto help = [&] { text(tool.help, {x, mid}, kFaint, 0, win.width - x - kGap - 8, 5.8f); };
        switch (s_o.tool) {
            case Tool::Brush: case Tool::Eraser: {
                // how it will look
                float const most = 11, r = std::clamp(s_o.size / 200 * most + 2, 2.f, most);
                rounded({x, py, h, h}, kDark);
                rounded({x + h / 2 - r / 2, mid - r / 2, r, r}, s_o.tool == Tool::Brush ? rgb(color()) : kFaint, r / 2, static_cast<GLubyte>(60 + 195 * s_o.opacity)), x += h + 4;
                slide("Size", s_o.size, 1, 200, false, 84, true), slide("Hardness", s_o.hardness, 0, 1, true), slide("Opacity", s_o.opacity, .05f, 1, true);
                toggle("Mirror", s_o.mirror, "Mirror\nDraws the same on the other side");
                break;
            }
            case Tool::Bucket: case Tool::Wand: slide("Tolerance", s_o.tolerance, 0, 1, true, 90), help(); break;
            case Tool::Gradient: toggle("Round", s_o.round, "From the middle to the outside"), help(); break;
            case Tool::Star: {
                slider({x, py, 74, h}, "Corners", std::to_string(s_o.corners), (s_o.corners - 3) / 17.f, [](float p) { s_o.corners = 3 + static_cast<int>(std::lround(p * 17)); }), x += 78;
                slide("Inner", s_o.inner, .1f, 1, true);
                [[fallthrough]];
            }
            case Tool::Rect: case Tool::Ellipse:
                toggle("Fill", s_o.fill, "Filled with the first color", 30), toggle("Outline", s_o.outline, "Around it, with the second color");
                if (s_o.outline) slide("Width", s_o.width, 1, 60, false, 74, true);
                if (s_o.tool != Tool::Star) help();
                break;
            case Tool::Line: case Tool::Pen: slide("Width", s_o.width, 1, 60, false, 74, true), help(); break;
            case Tool::Text: {
                input({x, py, 120, h}, s_o.text, "Your text", [](std::string const& s) { s_o.text = s; }), x += 124;
                CCRect const at{x, py, 96, h};
                rounded(at, kDark), text(fonts().empty() ? "no fonts" : fonts()[font()], {x + 5, mid}, kText, 0, 78, 6);
                icon("down", {at.getMaxX() - 8, mid}, 7, kFaint);
                zone(at, "Font", "Choose a font", [this](CCPoint) { m_fontScroll = static_cast<float>(font() - 4), openPanel(Panel::Fonts); }), x += 100;
                slide("Size", s_o.textSize, 6, 300, false, 66, true);
                toggle("B", s_o.bold, "Bold", 14), toggle("I", s_o.italic, "Italic", 14);
                if (win.width - x > 60) toggle("Outline", s_o.outline, "Around it, with the second color", 40);
                break;
            }
            case Tool::Move:
                if (auto s = chosen()) {
                    textButton({x, py, 44, h}, "Recolor", "Recolor\nGives it the first color, its outline the second", [this] { if (auto s = chosen(); s && usable()) s->fill = color(0), s->stroke = s->filled ? color(1) : color(0), commit(); }), x += 48;
                    if (s->closed) textButton({x, py, 36, h}, "Fill", "Filled", [this] { if (auto s = chosen(); s && usable()) s->filled = !s->filled, s->stroked |= !s->filled, commit(); }, s->filled), x += 40;
                    textButton({x, py, 40, h}, "Outline", "With an outline", [this] { if (auto s = chosen(); s && usable()) s->stroked = !s->stroked, s->filled |= !s->stroked && s->closed, s->stroked |= !s->closed, commit(); }, s->stroked), x += 44;
                    if (s->stroked) slider({x, py, 74, h}, "Width", shorter(s->width), std::sqrt(s->width / 60), [this](float p) { if (auto s = chosen()) s->width = std::max(.5f, std::round(p * p * 60)), redrawLayer(m_doc.active); }, "", [this] { commit(); }), x += 78;
                    break;
                }
                [[fallthrough]];
            default: help();
        }
    }
    void buildTools() {
        // first what looks around, then what paints, then what makes shapes
        static constexpr Tool order[] = {Tool::Move, Tool::Hand, Tool::Brush, Tool::Eraser, Tool::Bucket, Tool::Gradient, Tool::Wand, Tool::Dropper, Tool::Rect, Tool::Ellipse, Tool::Star, Tool::Line, Tool::Pen, Tool::Text};
        float const top = screen().height - 2 * kGap - kTop, h = 203, side = 18;
        card({kGap, top - h, kLeft, h});
        CCPoint const from{kGap + 3.5f, top - 4 - side};
        auto at = [&](int i) { return from + CCPoint{i % 2 * (side + 1), -(i / 2) * (side + 1) - (i >= 2) * 5.f - (i >= 8) * 5.f}; };
        for (int i = 0; i < 14; i++) if (order[i] == s_o.tool) m_pillTo = at(i) + CCPoint{side / 2, side / 2};
        if (m_pillAt == CCPoint{}) m_pillAt = m_pillTo;
        m_pill = put(look::rounded({side, side}, kAccent, 4), m_pillAt); // slides there, see update()
        for (int i : {2, 8}) box({kGap + 7, at(i).y + side + 2.5f, kLeft - 14, .5f}, kLine);
        for (int i = 0; i < 14; i++) {
            auto const t = order[i];
            auto const& info = kTools[static_cast<int>(t)];
            CCRect const r{at(i).x, at(i).y, side, side};
            icon(info.icon, middle(r), 11.5f, t == s_o.tool ? kWhite : kText);
            zone(r, info.name, fmt::format("{} ({})\n{}", info.name, static_cast<char>(info.key), info.help), [this, t](CCPoint) { setTool(t); });
        }
        float const y = at(13).y - 26;
        box({kGap + 7, y + 22, kLeft - 14, .5f}, kLine);
        for (int i : {1, 0}) { // the two colors
            CCRect const c = i ? CCRect{kGap + 18, y - 8, 17, 17} : CCRect{kGap + 7, y, 17, 17};
            rounded({c.origin.x - 1.3f, c.origin.y - 1.3f, 19.6f, 19.6f}, i == s_o.picked ? kWhite : kCard, 4.5f), rounded(c, rgb(color(i)), 3.5f);
            zone(c, i ? "Second color" : "First color", i ? "Second color\nOutlines and the end of gradients" : "First color\nBrushes and filling", [this, i](CCPoint) { s_o.picked = i, m_build = true; });
        }
        button({kGap + 28, y + 9.5f, 9, 9}, "swap", "Swap", "Swap the two colors (X)", [] { std::swap(s_o.color[0], s_o.color[1]), std::swap(s_o.alpha[0], s_o.alpha[1]); });
        CCRect const dim{kGap + 15, y - 20, 23, 6};
        icon("level", {kGap + 9, dim.getMidY()}, 8, kFaint);
        rounded(dim, kDark), rounded({dim.origin.x, dim.origin.y, std::max(5.f, 23 * (1 - s_o.dim)), 6}, kSoft);
        auto set = [this](CCPoint p) { s_o.dim = 1 - std::clamp(p.x / 23, 0.f, 1.f), m_build = true; };
        zone({dim.origin.x, dim.origin.y - 2, 23, 10}, "Level", "Level behind it\nHow much of the level you see", set, set);
    }
    static constexpr float kColors = 139; // how high that card is
    void buildColors() {
        float const x = screen().width - kGap - kRight + 7, top = screen().height - 2 * kGap - kTop, w = kRight - 14;
        card({x - 7, top - kColors, kRight, kColors});
        auto& c = s_o.color[s_o.picked];
        auto& alpha = s_o.alpha[s_o.picked];
        CCRect const sv{x, top - 55, w, 48};
        auto const hue = toColor({c.h, 1, 1}), full = toColor(c);
        gradient2(sv, {255, 255, 255, 255}, {hue.r, hue.g, hue.b, 255}, {1, 0});
        gradient2(sv, {0, 0, 0, 0}, {0, 0, 0, 255}, {0, -1});
        corners(sv, kCard, 3.5f);
        auto knob = [&](CCPoint at, float r, ccColor3B in) { for (auto [size, shade, a] : {std::tuple{r + .8f, ccColor3B{0, 0, 0}, 90}, {r, kWhite, 255}, {r - 1.2f, in, 255}}) rounded({at.x - size, at.y - size, 2 * size, 2 * size}, shade, size, static_cast<GLubyte>(a)); };
        knob(sv.origin + CCPoint{std::clamp(c.s * w, 2.f, w - 2), std::clamp(c.v * sv.size.height, 2.f, sv.size.height - 2)}, 4, rgb(full));
        auto setSv = [this, &c, sv](CCPoint p) { c.s = std::clamp(p.x / sv.size.width, 0.f, 1.f), c.v = std::clamp(p.y / sv.size.height, 0.f, 1.f), m_build = true; };
        zone(sv, "Color", "", setSv, setSv);

        float y = sv.getMinY() - 12;
        constexpr float bar = 7;
        for (int i = 0; i < 6; i++) { auto const a = toColor({i * 60.f, 1, 1}), b = toColor({i * 60.f + 60, 1, 1}); gradient2({x + w / 6 * i, y, w / 6, bar}, {a.r, a.g, a.b, 255}, {b.r, b.g, b.b, 255}, {1, 0}); }
        corners({x, y, w, bar}, kCard, bar / 2);
        auto along = [&](float part) { return CCPoint{x + std::clamp(part * w, bar / 2, w - bar / 2), y + bar / 2}; };
        knob(along(c.h / 360), 4, rgb(hue));
        auto setHue = [this, &c, w](CCPoint p) { c.h = std::clamp(p.x / w, 0.f, .9999f) * 360, m_build = true; };
        zone({x, y - 1, w, bar + 2}, "Hue", "Hue", setHue, setHue);
        y -= 11;
        for (int i = 0; i < 32; i++) box({x + i * w / 32, y + (i % 2) * bar / 2, w / 32, bar / 2}, {96, 92, 108}); // see-through
        gradient2({x, y, w, bar}, {full.r, full.g, full.b, 0}, {full.r, full.g, full.b, 255}, {1, 0}), corners({x, y, w, bar}, kCard, bar / 2);
        knob(along(alpha), 4, rgb(full));
        auto setAlpha = [this, &alpha, w](CCPoint p) { alpha = std::clamp(std::round(p.x / w * 20) / 20, .05f, 1.f), m_build = true; };
        zone({x, y - 1, w, bar + 2}, "Alpha", "Opacity of the color", setAlpha, setAlpha);

        y -= 17;
        rounded({x, y, 16, 12}, rgb(full));
        input({x + 19, y, 56, 12}, fmt::format("{:02X}{:02X}{:02X}", full.r, full.g, full.b), "Hex", [&c](std::string const& s) { if (auto v = cc3bFromHexString(s, true)) c = toHsv({v.unwrap().r, v.unwrap().g, v.unwrap().b}); }, 7);
        text(fmt::format("{:.0f}%", alpha * 100), {x + w, y + 6}, kFaint, 1, 30, 6, true);
        static constexpr uint32_t swatches[] = {0x000000, 0x5A5A66, 0xB4B4C0, 0xFFFFFF, 0xE84E96, 0xFF8FBE, 0x966EEB, 0x5B3FC4, 0x3A6BFF, 0x4CC9F0, 0x35E08C, 0x1F9D55, 0xFFD050, 0xFF9F1C, 0xE5383B, 0x7A1F1F};
        constexpr float sh = 8;
        float const each = (w + 2) / 8;
        y -= sh + 6;
        auto swatch = [&](int column, std::string id, std::optional<Color> k, std::string tip) {
            CCRect const at{x + column * each, y, each - 2, sh};
            if (!k) { rounded(at, kDark, 2); return; }
            rounded(at, k->r + k->g + k->b < 60 ? kLine : rgb(*k), 2);
            if (k->r + k->g + k->b < 60) rounded({at.origin.x + .4f, at.origin.y + .4f, at.size.width - .8f, sh - .8f}, rgb(*k), 1.8f); // or it can't be seen
            zone(at, std::move(id), std::move(tip), [this, &c, k](CCPoint) { c = toHsv(*k), m_build = true; });
        };
        for (int i = 0; i < 16; i++) {
            if (i == 8) y -= sh + 2;
            swatch(i % 8, fmt::format("swatch {}", i), Color{static_cast<uint8_t>(swatches[i] >> 16), static_cast<uint8_t>(swatches[i] >> 8), static_cast<uint8_t>(swatches[i])}, "");
        }
        y -= sh + 5;
        for (int i = 0; i < 8; i++) swatch(i, fmt::format("recent {}", i), i < static_cast<int>(s_o.recent.size()) ? std::optional(s_o.recent[i]) : std::nullopt, "Used last");
    }
    CCTexture2D* thumb(int i) {
        m_thumbs.resize(std::max(m_thumbs.size(), m_doc.layers.size()));
        if (!m_thumbs[i]) {
            auto const& from = m_canvas.look(m_doc, i);
            constexpr int w = 84, h = 56;
            float const k = std::max(static_cast<float>(from.w) / w, static_cast<float>(from.h) / h);
            Image tiny(w, h);
            for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) { // squares behind what is see-through
                uint8_t const shade = (x / 7 + y / 7) % 2 ? 74 : 58;
                tiny.at(x, y) = {shade, shade, static_cast<uint8_t>(shade + 10)};
                for (int s = 0; s < 4; s++) { // four points of each
                    float const px = (x + .25f + s % 2 * .5f - w / 2.f) * k + from.w / 2.f, py = (y + .25f + s / 2 * .5f - h / 2.f) * k + from.h / 2.f;
                    blend(tiny.at(x, y), from.get(static_cast<int>(std::floor(px)), static_cast<int>(std::floor(py))), 1.f / (4 - s));
                }
            }
            auto t = new CCTexture2D();
            t->initWithData(tiny.px.data(), kCCTexture2DPixelFormat_RGBA8888, w, h, {w, h});
            smooth(t);
            m_thumbs[i] = t, t->release();
        }
        return m_thumbs[i];
    }
    void buildLayers() {
        float const x = screen().width - kGap - kRight + 7, w = kRight - 14, top = screen().height - 3 * kGap - kTop - kColors;
        static constexpr float row = 18;
        auto l = m_doc.layer();
        if (!l) return;
        card({x - 7, kGap, kRight, top - kGap});
        float y = top - 18;
        slider({x, y, w - 15, 12}, "Opacity", fmt::format("{:.0f}%", l->opacity * 100), l->opacity, [this](float p) { m_doc.layer()->opacity = std::round(p * 20) / 20, redraw({0, 0, m_doc.w, m_doc.h}); }, "Opacity of the layer", [this] { commit(); });
        button({x + w - 12, y, 12, 12}, "glow", "Glow", "Glow\nAdds its light to what is behind it, like Blending", [this] { m_doc.layer()->glow = !m_doc.layer()->glow, commit(); }, l->glow);
        y -= 4;
        int const fits = std::max(1, static_cast<int>((y - kGap - 20) / row)), n = static_cast<int>(m_doc.layers.size());
        m_scroll = std::clamp(m_scroll, 0.f, static_cast<float>(std::max(0, n - fits)));
        for (int k = 0; k < fits; k++) {
            int const i = n - 1 - k - static_cast<int>(m_scroll);
            if (i < 0) break;
            auto& layer = m_doc.layers[i];
            CCRect const at{x - 3, y - (k + 1) * row + .5f, w + 6, row - 1};
            bool const on = i == m_doc.active;
            if (on) rounded({at.origin.x - .5f, at.origin.y - .5f, at.size.width + 1, at.size.height + 1}, kAccent, 4), rounded(at, {84, 41, 72}, 3.5f);
            auto drag = [this, i, fits, top = y, from = at.origin.y](CCPoint p) { // the line shows where it goes
                if (m_rename >= 0) return;
                float const now = (top - from - p.y) / row;
                int const line = std::clamp(static_cast<int>(std::lround(now)), 0, fits) + static_cast<int>(m_scroll), all = static_cast<int>(m_doc.layers.size());
                int const to = std::clamp(all - line, 0, all); // it goes below the one that is there now
                m_drag = i, m_dropAt = to == i || to == i + 1 ? -1 : to;
                m_drop->setPosition({screen().width - kGap - kRight / 2, top - (all - to - static_cast<int>(m_scroll)) * row});
            };
            zone(at, fmt::format("layer {}", i), "", [this, i](CCPoint) {
                if (m_clicked == i && m_time - m_clickedAt < .35f) m_rename = i;
                m_clicked = i, m_clickedAt = m_time;
                m_doc.active = i, m_shape = -1, m_build = true;
            }, drag, [this] { dropLayer(); });
            button({x - 2, at.origin.y + 2.5f, 12, 12}, layer.visible ? "eye" : "eye-off", fmt::format("eye {}", i), "Show or hide", [this, i] { m_doc.layers[i].visible = !m_doc.layers[i].visible, commit(); });
            auto pic = CCSprite::createWithTexture(thumb(i));
            pic->setBlendFunc({GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA});
            pic->setScale(21 / pic->getContentWidth()), put(pic, {x + 23, at.getMidY()});
            corners({x + 12.5f, at.getMidY() - 7, 21, 14}, on ? ccColor3B{84, 41, 72} : kCard, 2);
            if (i == m_rename) {
                input({x + 36, at.origin.y + 2.5f, w - 37, 12}, layer.name, "Name", [this, i](std::string const& s) { m_doc.layers[i].name = m_history[m_now].layers[i].name = s; }, 24)->focus();
                continue;
            }
            text(layer.name.empty() ? "No name" : layer.name, {x + 37, at.getMidY() + 3}, layer.visible ? kText : kOff, 0, w - 51, 6.2f, on);
            text(layer.vector ? fmt::format("{} shape{}", layer.shapes.size(), layer.shapes.size() == 1 ? "" : "s") : "Pixels", {x + 37, at.getMidY() - 4}, layer.visible ? kFaint : kOff, 0, w - 51, 4.8f);
            button({x + w - 11, at.origin.y + 2.5f, 12, 12}, layer.locked ? "lock" : "unlock", fmt::format("lock {}", i), "Lock\nNothing can change it then", [this, i] { m_doc.layers[i].locked = !m_doc.layers[i].locked, commit(); });
        }
        float const shown = static_cast<float>(fits) / n; // more than fit
        if (shown < 1) rounded({x + w + 3.6f, y - fits * row * (m_scroll / n + shown), 1.6f, fits * row * shown}, kLine, .8f);
        float at = x - 2;
        box({x, kGap + 18, w, .5f}, kLine);
        auto add = [&](char const* picture, char const* id, char const* tip, std::function<void()> f) { button({at, kGap + 2.5f, 13.5f, 13.5f}, picture, id, tip, std::move(f)), at += (w + 4) / 8; };
        add("pixels", "Add pixels", "New layer of pixels\nFor brushes and pictures", [this] { m_doc.add(nextName(false), false), m_shape = -1, commit(); });
        add("vectors", "Add shapes", "New layer of shapes\nThey stay sharp and can be changed later", [this] { m_doc.add(nextName(true), true), m_shape = -1, commit(); });
        add("copy", "Duplicate", "Duplicate (Ctrl+J)\nThe shape or the layer", [this] { duplicate(); });
        add("up", "Up", "Bring forward\nThe shape or the layer. Layers can be dragged too", [this] { raise(1); });
        add("down", "Down", "Send back\nThe shape or the layer. Layers can be dragged too", [this] { raise(-1); });
        add("merge", "Merge", "Merge with the layer below", [this] { mergeDown(); });
        add("mirror", "Mirror layer", "Mirror the layer\nAt the middle of the canvas", [this] { if (usable()) move(*m_doc.layer(), {-1, 0, 0, 1, static_cast<float>(m_doc.w), 0}), commit(); });
        add("trash", "Delete", "Delete the layer", [this] { removeLayer(); });
    }
    void dropLayer() {
        int const from = std::exchange(m_drag, -1), to = std::exchange(m_dropAt, -1);
        if (from < 0 || to < 0 || from >= static_cast<int>(m_doc.layers.size()) || to > static_cast<int>(m_doc.layers.size())) return;
        auto& all = m_doc.layers;
        if (to > from) std::rotate(all.begin() + from, all.begin() + from + 1, all.begin() + to), m_doc.active = to - 1;
        else std::rotate(all.begin() + to, all.begin() + from, all.begin() + from + 1), m_doc.active = to;
        commit();
    }
    void buildLow() {
        auto const in = area();
        bool const wide = in.size.width > 300;
        float const w = wide ? 292 : 196, y = kGap + kLow / 2;
        CCRect const all{in.getMidX() - w / 2, kGap, w, kLow};
        card(all);
        float x = all.origin.x + 3;
        auto line = [&] { box({x + 2, y - 4, .5f, 8}, kLine), x += 7; };
        auto by = [this](float f) { zoomBy(f, middle(area())); };
        button({x, y - 6.5f, 13, 13}, "minus", "Zoom out", "Zoom out\nOr with the wheel", [by] { by(1 / 1.25f); }), x += 13;
        m_zoomText = text("", {x + 12, y}, kText, .5f, 30, 6, true), x += 24;
        button({x, y - 6.5f, 13, 13}, "plus", "Zoom in", "Zoom in\nOr with the wheel", [by] { by(1.25f); }), x += 14;
        button({x, y - 6.5f, 13, 13}, "fit", "Fit", "Show all of the canvas (Ctrl+0)", [this] { fit(); }), x += 14;
        line();
        if (wide) m_position = text("", {x, y}, kFaint, 0, 40, 5.8f), x += 38, line();
        text(wide ? fmt::format("{} × {}  ·  {} × {} blocks", m_doc.w, m_doc.h, shorter(m_doc.w * m_doc.unit / 30), shorter(m_doc.h * m_doc.unit / 30)) : fmt::format("{} × {}", m_doc.w, m_doc.h), {x, y}, kFaint, 0, wide ? 96 : 48, 5.8f), x += wide ? 98 : 50;
        line();
        icon("objects", {x + 4, y}, 8, kFaint);
        m_objects = text("", {x + 11, y}, kText, 0, 60, 5.8f, true);
        zone({x, y - 6, all.getMaxX() - x - 3, 12}, "Objects", fmt::format("So many objects it takes now\nYour limit is {}", thousands(most())));
        showCount();
    }
    void buildHint() {
        if (!m_empty || !m_path.empty() || m_panel != Panel::None) return;
        auto const in = area();
        float const words = in.size.width > 280 ? 102 : 0;
        CCRect const at{in.getMidX() - 80 - words / 2, in.origin.y + 5, 160 + words, 20};
        m_in->addChild(m_hint = CCNode::create());
        auto const was = std::exchange(m_in, m_hint);
        card(at);
        if (words > 0) text("Draw something, or start with", {at.origin.x + 9, at.getMidY()}, kFaint, 0, 110, 6.2f);
        float x = at.origin.x + 4 + words;
        auto add = [&](char const* s, char const* picture, float w, std::function<void()> f) { textButton({x, at.origin.y + 3.5f, w, 13}, s, "", std::move(f), false, picture), x += w + 3; };
        add("A picture", "picture", 54, [this] { askPicture(); }), add("Clipboard", "paste", 54, [this] { paste(); }), add("File", "open", 36, [this] { open(); });
        m_in = was;
    }
    void buildPanel() {
        auto const win = screen();
        struct Look { char const *title, *done; float w, h; };
        static constexpr Look looks[] = {{}, {"New canvas", "Create", 200, 118}, {"Adjust colors", "Apply", 190, 172}, {"Turn into shapes", "Apply", 190, 104}, {"Place in level", "Place it", 216, 154}, {"", nullptr, 132, 176}, {"Keys and tips", nullptr, 340, 206}};
        auto const& is = looks[static_cast<int>(m_panel)];
        bool const aside = m_panel == Panel::Adjust || m_panel == Panel::Trace, list = m_panel == Panel::Fonts; // to see what it does
        float const w = is.w, h = is.h;
        // nothing behind it. next to a list a click closes it
        zone({0, 0, win.width, win.height}, "", "", list || m_panel == Panel::Help ? [this](CCPoint) { closePanel(false); } : std::function<void(CCPoint)>{});
        CCRect at{(win.width - w) / 2, (win.height - h) / 2, w, h};
        if (aside) at.origin = CCPoint{area().getMaxX() - w, area().getMaxY() - h};
        if (list) at.origin = CCPoint{std::min(192.f, win.width - w - kGap), area().getMaxY() - h + kGap};
        if (!aside && !list) box({-win.width, -win.height, 3 * win.width, 3 * win.height}, {8, 6, 14}, 150);
        card(at);
        float const x = at.origin.x + 10, inner = w - 20;
        float y = at.getMaxY() - 14;
        text(is.title, {x, y}, kWhite, 0, inner, 8.4f, true);
        y -= 9;
        if (list) {
            auto const& all = fonts();
            constexpr int rows = 12;
            constexpr float row = 14;
            m_fontScroll = std::clamp(m_fontScroll, 0.f, std::max(0.f, static_cast<float>(all.size()) - rows));
            for (int k = 0; k < rows && k + m_fontScroll < all.size(); k++) {
                int const i = k + static_cast<int>(m_fontScroll);
                CCRect const r{at.origin.x + 4, at.getMaxY() - 4 - (k + 1) * row, w - 11, row};
                if (i == font()) rounded(r, kAccent);
                text(all[i], {r.origin.x + 6, r.getMidY()}, i == font() ? kWhite : kText, 0, r.size.width - 12, 6.2f, i == font());
                zone(r, fmt::format("font {}", i), "", [this, i](CCPoint) { s_o.font = i, closePanel(false); });
            }
            float const shown = std::min(1.f, static_cast<float>(rows) / std::max<size_t>(all.size(), 1)), high = h - 8, size = std::max(8.f, high * shown);
            if (shown < 1) rounded({at.getMaxX() - 5, at.getMaxY() - 4 - size - (high - size) * m_fontScroll / (all.size() - rows), 2, size}, kLine, 1);
            return;
        }
        auto row = [&](char const* name, std::string const& shown, float value, std::function<void(float)> set, char const* tip = "") { y -= 16.5f, slider({x, y, inner, 13.5f}, name, shown, value, std::move(set), tip); };
        auto number = [&](char const* name, int& v, int lo, int hi, std::string const& unit, char const* tip = "", bool live = false) {
            row(name, std::to_string(v) + unit, std::sqrt(static_cast<float>(v - lo) / (hi - lo)), [this, &v, lo, hi, live](float p) { int const now = lo + static_cast<int>(std::lround(p * p * (hi - lo))); if (now != v) { v = now, m_count = true; if (live) preview(); } }, tip);
        };
        auto half = [&](char const* name, float& v) { row(name, fmt::format("{:+.0f}%", v * 100), v / 2 + .5f, [this, &v](float p) { float const now = std::round((p * 2 - 1) * 20) / 20; if (now != v) v = now, preview(); }); };
        switch (m_panel) {
            case Panel::New:
                number("Width", m_new.w, 1, 100, " blocks"), number("Height", m_new.h, 1, 60, " blocks"), number("Pixels per block", m_new.detail, 4, 120, "", "More is sharper\nShapes are always sharp in the level");
                y -= 10;
                text("This replaces your drawing. Save it first if you need it", {x, y}, kWarn, 0, inner, 5.8f);
                break;
            case Panel::Adjust: {
                half("Brightness", m_adjust.brightness), half("Contrast", m_adjust.contrast), half("Saturation", m_adjust.saturation);
                row("Hue", fmt::format("{:+.0f}°", m_adjust.hue), m_adjust.hue / 360 + .5f, [this](float p) { m_adjust.hue = std::round((p - .5f) * 72) * 5, preview(); });
                number("Blur", m_adjust.blur, 0, 40, "", "Only for pixels", true), number("Steps per color", m_adjust.levels, 0, 16, "", "Fewer steps look like a poster", true);
                y -= 16.5f;
                textButton({x, y, inner / 2 - 2, 13.5f}, "Invert", "Turns every color around", [this] { m_adjust.invert = !m_adjust.invert, preview(); }, m_adjust.invert);
                textButton({x + inner / 2 + 2, y, inner / 2 - 2, 13.5f}, "Black and white", "No colors", [this] { m_adjust.gray = !m_adjust.gray, preview(); }, m_adjust.gray);
                break;
            }
            case Panel::Trace:
                number("Colors", m_trace.colors, 1, 48, "", "", true);
                row("Smoothness", fmt::format("{:.0f}%", m_trace.smooth / 3 * 100), m_trace.smooth / 3, [this](float p) { m_trace.smooth = std::round(p * 30) / 10, preview(); }, "Smoother also needs fewer objects");
                number("Smallest spot", m_trace.least, 1, 400, " pixels", "Smaller ones get left out", true);
                break;
            case Panel::Place: {
                auto& p = s_o.place;
                number("Pixel size", p.quality.cell, 1, 24, "", "Size of the pixels in the level\nBigger ones need a lot fewer objects"), number("Colors", p.quality.colors, 2, 256, "", "Of every pixel layer\nFewer need fewer objects");
                static constexpr std::pair<int, char const*> layers[] = {{-5, "B5"}, {-3, "B4"}, {-1, "B3"}, {1, "B2"}, {3, "B1"}, {5, "T1"}, {7, "T2"}, {9, "T3"}, {11, "T4"}};
                y -= 17;
                text("Z layer", {x + 1, y + 7}, kFaint, 0, 26, 5.8f);
                float const from = x + 28, each = (inner - 28) / 9;
                rounded({from, y, inner - 28, 13.5f}, kDark);
                for (int i = 0; i < 9; i++) {
                    CCRect const r{from + i * each, y, each, 13.5f};
                    bool const on = layers[i].first == p.zLayer;
                    if (on) rounded(r, kAccent);
                    text(layers[i].second, middle(r), on ? kWhite : kFaint, .5f, each - 2, 5.8f, on);
                    zone(r, layers[i].second, "", [this, &p, i](CCPoint) { p.zLayer = layers[i].first, m_build = true; });
                }
                y -= 16.5f;
                textButton({x, y, inner / 2 - 2, 13.5f}, "Own group", "All of it gets a new group", [&p] { p.group = !p.group; }, p.group);
                textButton({x + inner / 2 + 2, y, inner / 2 - 2, 13.5f}, "High detail", "Hidden in low detail mode", [&p] { p.highDetail = !p.highDetail; }, p.highDetail);
                y -= 15;
                bool const many = m_pieces.size() > most();
                text(thousands(m_pieces.size()) + " objects", {x + inner / 2, y}, many ? kWarn : kGood, .5f, inner, 11, true);
                text(many ? fmt::format("over your limit of {}", thousands(most())) : fmt::format("{} color channel{}", m_channels, m_channels == 1 ? "" : "s"), {x + inner / 2, y - 11}, kFaint, .5f, inner, 5.8f);
                break;
            }
            case Panel::Help: {
                static constexpr std::pair<char const*, char const*> keys[] = {
                    {"Wheel", "Zoom"}, {"Space", "Hold it to look around"}, {"Right click", "Take a color"}, {"Shift", "Squares, straight lines, steps"}, {"Ctrl", "Hold it to not snap to the canvas"}, {"[  ]", "Size of the brush"}, {"X", "Swap the two colors"}, {"Arrows", "Move by 1, with Shift by 10"}, {"Delete", "Delete the shape"},
                    {"Ctrl Z", "Undo"}, {"Ctrl Y", "Redo"}, {"Ctrl J", "Duplicate"}, {"Ctrl V", "Picture from the clipboard"}, {"Ctrl S", "Save"}, {"Ctrl O", "Open"}, {"Ctrl 0", "Show all of the canvas"}, {"Ctrl Enter", "Place in level"}, {"Esc", "Let go, close"}};
                for (int i = 0; i < 18; i++) {
                    float const left = x + i / 9 * (inner / 2 + 4), line = y - 9 - i % 9 * 15.5f;
                    cap(keys[i].first, {left, line});
                    text(keys[i].second, {left + 48, line}, kText, 0, inner / 2 - 50, 6.2f);
                }
                text("Every tool has a letter, hold the mouse over it to see which one. Double click a layer to rename it, drag it to move it.", {x, at.origin.y + 20}, kFaint, 0, inner, 5.8f);
                text("The drawing stays when you close the Studio.", {x, at.origin.y + 11}, kFaint, 0, inner, 5.8f);
                zone(at, "", "", [this](CCPoint) { closePanel(false); });
                return;
            }
            default: break;
        }
        float const half2 = inner / 2 - 2;
        textButton({x, at.origin.y + 9, half2, 16}, "Cancel", "Cancel (Esc)", [this] { closePanel(false); });
        textButton({x + half2 + 4, at.origin.y + 9, half2, 16}, is.done, fmt::format("{} (Enter)", is.done), [this] { closePanel(true); }, true);
    }
    float cap(std::string const& key, CCPoint at) { // looks like the key
        auto l = look::text(key, 5.6f, kWhite, true);
        float const w = std::max(11.f, l->getScaledContentWidth() + 7);
        rounded({at.x, at.y - 6, w, 11}, kDark), rounded({at.x, at.y - 5, w, 10.5f}, kButton);
        put(l, {at.x + w / 2, at.y + .3f});
        return w;
    }

    // == every frame

    void update(float dt) override {
        if (m_closing) return shut();
        m_time += dt;
        if (m_pan && !m_held && mouse() != *m_pan && !m_pressed) { // the middle button gives no touches
            auto const at = mouse();
            if (s_o.tool != Tool::Hand && !m_space) objects()->setPosition(objects()->getPosition() + at - *m_pan), m_pan = at;
        }
        m_dim->setOpacity(static_cast<GLubyte>(s_o.dim * 255));
        auto const at = toScreen({0, 0}), to = toScreen({100, 0}) - at; // the canvas rotation of the editor turns it too
        m_world->setPosition(at);
        m_world->setScale(to.getLength() / 100);
        m_world->setRotation(-CC_RADIANS_TO_DEGREES(std::atan2(to.y, to.x)));
        count(dt);
        if (m_rename >= 0 && !m_build && !CCIMEDispatcher::sharedDispatcher()->hasDelegate()) m_rename = -1, m_build = true; // done with Enter
        if (std::exchange(m_build, false)) build();
        slide();
        m_pillAt = m_pillAt + (m_pillTo - m_pillAt) * std::min(1.f, dt * 20);
        if (m_pill) m_pill->setPosition(m_pillAt);
        if (m_hint) m_hint->setVisible(!m_pressed);
        m_drop->setVisible(m_dropAt >= 0);
        overlay();
        hover(dt);
    }
    void hover(float dt) {
        auto const at = mouse();
        Zone const* z = nullptr;
        for (size_t i = m_zones.size(); i-- && !z;) if (m_zones[i].at.containsPoint(at)) z = &m_zones[i];
        if (m_zoomText) m_zoomText->setText(fmt::format("{:.0f}%", zoom() * 100));
        if (m_position) { auto const c = toCanvas(at); m_position->setText(z ? "" : fmt::format("{:.0f}, {:.0f}", c.x, c.y)); }
        std::string const id = z ? z->id : "";
        if (id != m_hovered) m_hovered = id, m_hoverTime = 0, removeTip();
        bool const lit = z && !id.empty() && z->at.size.height < 30;
        float const now = m_glow->getOpacity(), to = lit ? m_held ? 40.f : 26.f : 0.f;
        m_glow->setOpacity(static_cast<GLubyte>(std::lround(now + (to - now) * std::min(1.f, dt * 18))));
        if (lit) m_glow->setContentSize(z->at.size), m_glow->setPosition(middle(z->at));
        if (!z || id.empty()) return;
        if (m_held) { removeTip(); return; }
        if ((m_hoverTime += dt) > .4f && !m_keep && !z->tip.empty()) showTip(*z);
    }
    // "What it is (its key)\nand more about it"
    void showTip(Zone const& z) {
        auto const end = z.tip.find('\n');
        std::string title = z.tip.substr(0, end), key;
        if (auto const k = title.rfind(" ("); k != std::string::npos && title.ends_with(')')) key = title.substr(k + 2, title.size() - k - 3), title.resize(k);
        auto node = CCNode::create();
        auto const was = std::exchange(m_in, node);
        auto name = look::text(title, 6.6f, kWhite, true), more = look::text(end == std::string::npos ? "" : z.tip.substr(end + 1), 5.8f, kFaint);
        more->setMaxWidth(170 / .58f);
        float w = name->getScaledContentWidth(), const high = end == std::string::npos ? 0 : more->getScaledContentHeight() + 3;
        if (!key.empty()) w += 5 + std::max(11.f, look::text(key, 5.6f, kWhite, true)->getScaledContentWidth() + 7);
        CCSize const size{std::max(w, high > 0 ? more->getScaledContentWidth() : 0) + 14, high + 19};
        CCRect const r{-size.width / 2, -size.height / 2, size.width, size.height};
        put(shadow(r.size), {0, -2}), rounded({r.origin.x - .5f, r.origin.y - .5f, size.width + 1, size.height + 1}, kLine, 5.5f), rounded(r, kDark, 5);
        name->setAnchorPoint({0, .5f}), put(name, {r.origin.x + 7, r.getMaxY() - 9.5f});
        if (!key.empty()) cap(key, {r.origin.x + 12 + name->getScaledContentWidth(), r.getMaxY() - 9.5f});
        if (high > 0) more->setAnchorPoint({0, 1}), put(more, {r.origin.x + 7, r.getMaxY() - 17});
        m_in = was;
        auto const win = screen();
        bool const above = z.at.getMinY() < 90;
        node->setPosition({std::clamp(z.at.getMidX(), size.width / 2 + 4, win.width - size.width / 2 - 4), above ? z.at.getMaxY() + size.height / 2 + 5 : z.at.getMinY() - size.height / 2 - 5});
        if (z.at.getMaxX() < kGap + kLeft && z.at.getMaxY() < win.height - kGap - kTop) node->setPosition({2 * kGap + kLeft + size.width / 2, std::max(z.at.getMidY(), size.height / 2 + kGap)}); // tools have it next to them
        node->setScale(.9f), node->runAction(CCEaseOut::create(CCScaleTo::create(.1f, 1), 2));
        addChild(node, 3);
        m_keep = node;
    }
    void removeTip() { if (m_keep) m_keep->removeFromParent(), m_keep = nullptr; }
    void chip(std::string const& s) { // next to the mouse
        m_chip->setVisible(!s.empty()), m_chipBack->setVisible(!s.empty());
        if (s.empty()) return;
        m_chip->setText(s);
        auto const at = mouse() + CCPoint{14 + m_chip->getScaledContentWidth() / 2, -12};
        m_chip->setPosition(at), m_chipBack->setPosition(at), m_chipBack->setContentSize({m_chip->getScaledContentWidth() + 9, 12});
    }

    void polyline(Loop const& l, bool closed, float width, ccColor4F c) {
        for (size_t i = 0; i + (closed ? 0 : 1) < l.size(); i++) m_over->drawSegment(toScreen(l[i]), toScreen(l[(i + 1) % l.size()]), width, c);
    }
    void overlay() {
        m_over->clear();
        ccColor4F const white{1, 1, 1, .95f}, dark{0, 0, 0, .6f}, pink{kAccent.r / 255.f, kAccent.g / 255.f, kAccent.b / 255.f, 1};
        Loop const edge{{0, 0}, {static_cast<float>(m_doc.w), 0}, {static_cast<float>(m_doc.w), static_cast<float>(m_doc.h)}, {0, static_cast<float>(m_doc.h)}};
        polyline(edge, true, .9f, dark), polyline(edge, true, .4f, {1, 1, 1, .5f});
        // darker around the canvas
        m_shade->clear();
        float const w = static_cast<float>(m_doc.w), h = static_cast<float>(m_doc.h), out = 2000 / zoom();
        for (auto [a, b] : {std::pair{Vec{-out, -out}, Vec{w + out, 0}}, {{-out, h}, {w + out, h + out}}, {{-out, 0}, {0, h}}, {{w, 0}, {w + out, h}}}) {
            CCPoint q[] = {toScreen(a), toScreen({b.x, a.y}), toScreen(b), toScreen({a.x, b.y})};
            m_shade->drawPolygon(q, 4, {.04f, .03f, .06f, .5f}, 0, {0, 0, 0, 0});
        }
        for (auto [up, to] : m_guides) polyline(up ? Loop{{to, 0}, {to, h}} : Loop{{0, to}, {w, to}}, false, .5f, {kGood.r / 255.f, kGood.g / 255.f, kGood.b / 255.f, 1});
        std::string size;
        if (m_pressed && (s_o.tool == Tool::Rect || s_o.tool == Tool::Ellipse || s_o.tool == Tool::Star)) size = fmt::format("{:.0f} × {:.0f}", std::abs(m_to.x - m_from.x), std::abs(m_to.y - m_from.y));
        if (m_pressed && s_o.tool == Tool::Line) size = fmt::format("{:.0f}", distance(m_from, m_to));
        if (m_pressed && s_o.tool == Tool::Move && m_grab >= 0 && !(m_from == m_to)) if (auto f = frame()) {
            auto const& m = f->at;
            if (m_grab == 9) size = fmt::format("{:+.0f}, {:+.0f}", m.tx - m_start.tx, m.ty - m_start.ty);
            else if (m_grab == 8) size = fmt::format("{:.0f}°", std::atan2(m.b, m.a) * 180 / kPi);
            else size = fmt::format("{:.0f} × {:.0f}", std::hypot(m.a, m.b) * (f->hi.x - f->lo.x), std::hypot(m.c, m.d) * (f->hi.y - f->lo.y));
        }
        chip(size);
        if (s_o.mirror && (s_o.tool == Tool::Brush || s_o.tool == Tool::Eraser)) polyline({{m_doc.w / 2.f, 0}, {m_doc.w / 2.f, static_cast<float>(m_doc.h)}}, false, .3f, pink);
        auto const at = mouse();
        auto square = [&](CCPoint p, float r, ccColor4F c) { CCPoint q[] = {p + CCPoint{-r, -r}, p + CCPoint{r, -r}, p + CCPoint{r, r}, p + CCPoint{-r, r}}; m_over->drawPolygon(q, 4, c, 0, c); };
        if (s_o.tool == Tool::Move && m_panel == Panel::None) if (auto f = frame()) {
            auto const h = handles(*f);
            Loop corners;
            for (int i : {0, 2, 4, 6}) corners.push_back(f->at(h[i]));
            polyline(corners, true, .9f, dark), polyline(corners, true, .45f, pink);
            auto const turn = turnHandle(*f);
            m_over->drawSegment(toScreen(f->at(h[1])), turn, .45f, pink);
            m_over->drawDot(turn, 3.4f, pink), m_over->drawDot(turn, 2.4f, white);
            for (auto p : h) square(toScreen(f->at(p)), 2.8f, pink), square(toScreen(f->at(p)), 2, white);
        }
        if (m_pressed && (s_o.tool == Tool::Rect || s_o.tool == Tool::Ellipse || s_o.tool == Tool::Star || s_o.tool == Tool::Line)) {
            auto const s = dragged();
            for (auto& l : s.outline()) polyline(l, s.closed, .9f, dark), polyline(l, s.closed, .5f, white);
        }
        if (m_pressed && s_o.tool == Tool::Gradient) polyline({m_from, m_to}, false, .9f, dark), polyline({m_from, m_to}, false, .5f, white), m_over->drawDot(toScreen(m_from), 2.5f, white), m_over->drawDot(toScreen(m_to), 2.5f, pink);
        if (m_pressed && s_o.tool == Tool::Brush && !m_points.empty()) { auto const c = color(); polyline(m_points, false, s_o.size * zoom() / 2, {c.r / 255.f, c.g / 255.f, c.b / 255.f, s_o.opacity * c.a / 255}); }
        if (!m_path.empty()) {
            polyline(pathLoop(false), false, .9f, dark), polyline(pathLoop(false), false, .5f, white);
            if (!m_bending && !over(at)) polyline({m_path.back().at, toCanvas(at)}, false, .3f, {1, 1, 1, .5f});
            for (auto& k : m_path) {
                if (!(k.out == Vec{})) polyline({k.at - k.out, k.at + k.out}, false, .3f, pink), m_over->drawDot(toScreen(k.at + k.out), 1.8f, pink), m_over->drawDot(toScreen(k.at - k.out), 1.8f, pink);
                square(toScreen(k.at), 2.6f, pink), square(toScreen(k.at), 1.8f, white);
            }
        }
        if ((s_o.tool == Tool::Brush || s_o.tool == Tool::Eraser) && !over(at)) { // how big it is
            float const r = std::max(1.f, s_o.size * zoom() / 2);
            constexpr int n = 40;
            for (int i = 0; i < n; i++) { auto p = [&](int k) { return at + CCPoint{std::cos(2 * kPi * k / n), std::sin(2 * kPi * k / n)} * r; }; m_over->drawSegment(p(i), p(i + 1), .7f, dark), m_over->drawSegment(p(i), p(i + 1), .35f, white); }
        }
    }
};

static void toggle() {
    if (s_open) return s_open->leave();
    auto editor = LevelEditorLayer::get();
    if (!editor || !editor->m_editorUI || editor->m_playbackMode != PlaybackMode::Not || editor->m_editorUI->m_isPaused) return;
    editor->addChild(Window::create(editor->m_editorUI), 10000);
}

struct $modify(StudioUI, EditorUI) {
    static void onModify(auto& self) { (void)self.setHookPriorityAfterPost("EditorUI::init", "geode.node-ids"); }

    bool init(LevelEditorLayer* editor) {
        if (!EditorUI::init(editor)) return false;
        if (!Mod::get()->getSettingValue<bool>("studio-enabled")) return true;
        addEventListener(KeybindSettingPressedEventV3(Mod::get(), "keybind-studio"), [](Keybind const&, bool down, bool repeat, double) { if (down && !repeat) toggle(); });
        auto sprite = CircleButtonSprite::create(CCSprite::create("st-studio.png"_spr), CircleBaseColor::Pink);
        sprite->setScale(.55f);
        auto item = CCMenuItemExt::createSpriteExtra(sprite, [](auto) { toggle(); });
        item->setID("studio-open"_spr);
        auto menu = getChildByID("undo-menu");
        if (!menu) menu = CCMenu::create(), menu->setPosition({160, CCDirector::get()->getWinSize().height - 20}), addChild(menu, 10);
        menu->addChild(item);
        menu->updateLayout();
        return true;
    }
    void showUI(bool show) { // also when a playtest starts or ends
        EditorUI::showUI(show);
        for (auto id : {"studio-open"_spr, "gap-tools-open"_spr}) if (auto b = getChildByIDRecursive(id)) b->setVisible(show && m_editorLayer->m_playbackMode != PlaybackMode::Playing);
    }
};

#ifdef GEOSTUDIO_SELFTEST
bool testClick(std::string const& id, CCPoint part) { return s_open && s_open->testClick(id, part); }
void testDrag(std::vector<Vec> const& points) { s_open->testDrag(points); }
Document& testDocument() { return s_open->testDocument(); }
Canvas& testCanvas() { return s_open->testCanvas(); }
CCPoint testCorner() { return s_open->testCorner(); }
bool testImport(std::filesystem::path const& p) { return s_open->testImport(p); }
void testKey(enumKeyCodes key, bool ctrl) { s_open->testKey(key, ctrl); }
size_t testPieces() { return s_open->testPieces(); }
bool testOpen() { return s_open; }
void testMouse(std::optional<CCPoint> at) { s_open->testMouse(at); }
CCPoint testWhere(std::string const& id) { return s_open->testWhere(id); }
#endif

} // namespace studio
