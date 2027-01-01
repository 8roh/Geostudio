// The window of the Studio. Everything in it is a zone: a rectangle that knows what happens when it gets pressed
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

// how it looks
static constexpr ccColor3B kPanel{40, 38, 47}, kDark{27, 25, 32}, kLine{62, 58, 74}, kButton{58, 54, 70}, kHover{255, 255, 255}, kAccent{232, 78, 150}, kSoft{150, 110, 235}, kText{226, 222, 236}, kFaint{150, 144, 168};
static constexpr float kTop = 22, kOptions = 19, kStatus = 13, kLeft = 46, kRight = 126;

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
    enum class Panel { None, New, Adjust, Trace, Place };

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
    CCSprite* m_picture = nullptr;
    CCDrawNode *m_over = nullptr, *m_hover = nullptr;
    CCNode* m_tip = nullptr;
    Label* m_position = nullptr;
    std::vector<Ref<CCTexture2D>> m_thumbs;

    std::vector<Zone> m_zones;
    std::optional<Zone> m_held;
    std::string m_hovered;
    float m_hoverTime = 0;
    bool m_build = true, m_closing = false, m_pressed = false, m_space = false, m_shift = false, m_restore = true;
    float m_scroll = 0;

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
    std::vector<Piece> m_pieces; // the last estimate
    bool m_count = true;

    static CCSize screen() { return CCDirector::get()->getWinSize(); }
    bool shift() const { return m_shift; }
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
    size_t testPieces() { return m_pieces.size(); }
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
        m_world = CCNode::create();
        addChild(m_world);
        m_picture = CCSprite::create();
        m_picture->setAnchorPoint({0, 1});
        m_world->addChild(m_picture);
        for (auto d : {&m_over, &m_hover}) *d = CCDrawNode::create(), (*d)->m_bUseArea = false;
        addChild(m_over);
        m_chrome = CCNode::create();
        addChild(m_chrome, 1);
        addChild(m_hover, 2);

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
        auto const middle = objects()->convertToNodeSpace(CCPoint{(screen().width + kLeft - kRight) / 2, (screen().height - kTop - kOptions + kStatus) / 2});
        auto grid = [](float v) { return std::round(v / 30) * 30; };
        m_corner = CCPoint{grid(middle.x - m_doc.w * m_doc.unit / 2), grid(middle.y + m_doc.h * m_doc.unit / 2)};
        m_corner.y = std::max(m_corner.y, 90 + m_doc.h * m_doc.unit); // not in the ground
        m_history = {m_doc}, m_now = 0, m_shape = -1, m_path.clear();
        refresh();
        fit();
    }
    void fit() {
        auto const win = screen();
        float const w = win.width - kLeft - kRight - 24, h = win.height - kTop - kOptions - kStatus - 24;
        m_ui->updateZoom(std::clamp(std::min(w / (m_doc.w * m_doc.unit), h / (m_doc.h * m_doc.unit)), .05f, 8.f));
        auto const at = toScreen({m_doc.w / 2.f, m_doc.h / 2.f});
        objects()->setPosition(objects()->getPosition() + CCPoint{kLeft + 12 + w / 2, kStatus + 12 + h / 2} - at);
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
    void refresh() { m_canvas.forget(), m_thumbs.clear(), redraw({0, 0, m_doc.w, m_doc.h}), m_build = true; }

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
        commit();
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
        m_tip = nullptr, m_hoverTime = 0;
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
                m_path.push_back({m_from, {}}), m_bending = true;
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
                if (std::exchange(m_stroke, std::nullopt)) { commit(); break; }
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
            if (over(at)) { if (at.x > screen().width - kRight) m_scroll += y > 0 ? 1.f : -1.f, m_build = true; return ListenerResult::Stop; }
            float const z = std::clamp(objects()->getScale() * (y > 0 ? 1 / 1.12f : 1.12f), .05f, 20.f);
            // what is below the mouse stays there
            auto const keep = objects()->convertToNodeSpace(at);
            m_ui->updateZoom(z);
            objects()->setPosition(objects()->getPosition() + at - objects()->convertToWorldSpace(keep));
            return ListenerResult::Stop;
        }, -1000);
    }
    static CCPoint mouse() {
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
            default: return;
        }
        if (m_panel != Panel::None) { if (key == KEY_Escape) closePanel(false); else if (key == KEY_Enter) closePanel(true); return; }
        float const by = withShift ? 10.f : 1.f;
        switch (key) {
            case KEY_Escape: if (!m_path.empty()) m_path.clear(); else if (m_shape >= 0) m_shape = -1; else leave(); return;
            case KEY_Enter: case KEY_NumEnter: return finishPath(false);
            case KEY_Backspace: if (!m_path.empty()) { m_path.pop_back(); return; } [[fallthrough]];
            case KEY_Delete: return erase();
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
        if (m_panel != Panel::None) closePanel(false);
        if (!m_path.empty()) finishPath(false);
        if (p == Panel::Adjust || p == Panel::Trace) if (!usable()) return;
        if (p == Panel::Trace) {
            if (m_doc.layer()->vector) return say("These are shapes already");
            m_doc.add(m_doc.layer()->name + " shapes", true), m_doc.layers[m_doc.active - 1].visible = false;
        }
        m_panel = p, m_adjust = {}, m_count = true, m_build = true;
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
    void estimate() { m_count = false, m_pieces = pieces(m_doc, s_o.place.quality); }
    void put() {
        estimate();
        if (m_pieces.empty()) return say("There is nothing to place yet");
        auto const most = static_cast<size_t>(Mod::get()->getSettingValue<int64_t>("studio-max-objects"));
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

    void box(CCRect r, ccColor3B c, GLubyte alpha = 255) {
        auto l = CCLayerColor::create({c.r, c.g, c.b, alpha}, r.size.width, r.size.height);
        l->setPosition(r.origin);
        m_chrome->addChild(l);
    }
    void rounded(CCRect r, ccColor3B c, GLubyte alpha = 255, float corner = .16f) {
        auto b = NineSlice::create("square02b_001.png");
        b->setScaleMultiplier(corner);
        b->setContentSize(r.size);
        b->setPosition(r.origin + r.size / 2);
        b->setColor(c), b->setOpacity(alpha);
        m_chrome->addChild(b);
    }
    void gradient2(CCRect r, ccColor4B from, ccColor4B to, CCPoint along) {
        auto g = CCLayerGradient::create(from, to, along);
        g->setContentSize(r.size), g->setPosition(r.origin);
        m_chrome->addChild(g);
    }
    float text(std::string const& s, CCPoint at, ccColor3B c = kText, float anchor = 0, float width = 200, float scale = .5f) { // gives back how wide it is
        auto l = Label::create(s, "chatFont.fnt");
        l->setAnchorPoint({anchor, .5f}), l->setPosition(at), l->setColor(c);
        l->setScale(std::min(scale, width / std::max(l->getContentWidth(), 1.f)));
        m_chrome->addChild(l);
        return l->getScaledContentWidth();
    }
    void icon(char const* name, CCPoint at, float size, ccColor3B c = kText) {
        auto s = CCSprite::create(fmt::format("{}/st-{}.png", Mod::get()->getID(), name).c_str());
        if (!s) return;
        s->setScale(size / s->getContentWidth()), s->setPosition(at), s->setColor(c);
        m_chrome->addChild(s);
    }
    void zone(CCRect at, std::string id, std::string tip, std::function<void(CCPoint)> down = {}, std::function<void(CCPoint)> drag = {}, std::function<void()> up = {}) { m_zones.push_back({at, std::move(id), std::move(tip), std::move(down), std::move(drag), std::move(up)}); }
    void button(CCRect at, char const* picture, std::string id, std::string tip, std::function<void()> f, bool on = false, bool can = true) {
        if (on) rounded(at, kAccent);
        icon(picture, at.origin + at.size / 2, std::min(at.size.width, at.size.height) * .68f, can ? kText : ccColor3B{92, 88, 106});
        zone(at, std::move(id), std::move(tip), [this, f](CCPoint) { f(), m_build = true; });
    }
    void textButton(CCRect at, std::string const& s, std::string tip, std::function<void()> f, bool on = false) {
        rounded(at, on ? kAccent : kButton);
        text(s, at.origin + at.size / 2, kText, .5f, at.size.width - 6);
        zone(at, s, std::move(tip), [this, f](CCPoint) { f(), m_build = true; });
    }
    // a bar that fills up with its name and value in it. `value` and what `set` gets go from 0 to 1
    void slider(CCRect at, std::string id, std::string const& shown, float value, std::function<void(float)> set, std::string tip = "", std::function<void()> done = {}) {
        rounded(at, kDark);
        float const w = at.size.width - 2;
        if (value > .01f) rounded({at.origin.x + 1, at.origin.y + 1, std::max(4.f, w * std::min(value, 1.f)), at.size.height - 2}, kSoft, 120);
        text(id, at.origin + CCPoint{5, at.size.height / 2}, kText, 0, w * .6f, .46f);
        text(shown, at.origin + CCPoint{at.size.width - 5, at.size.height / 2}, kText, 1, w * .4f, .46f);
        auto move = [this, w, set](CCPoint p) { set(std::clamp((p.x - 1) / w, 0.f, 1.f)), m_build = true; };
        zone(at, id, std::move(tip), move, move, std::move(done));
    }
    TextInput* input(CCRect at, std::string const& value, std::string const& hint, std::function<void(std::string const&)> f, int most = 200) {
        auto in = TextInput::create(CCSize{at.size.width / .5f, at.size.height / .5f}, hint, "chatFont.fnt");
        in->setScale(.5f);
        in->getBGSprite()->setColor(kDark), in->getBGSprite()->setOpacity(255);
        in->setCommonFilter(CommonFilter::Any);
        in->setMaxCharCount(most);
        in->setString(value);
        in->setPosition(at.origin + at.size / 2);
        in->setCallback([f](std::string const& s) { f(s); });
        m_chrome->addChild(in);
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
        m_tip = nullptr, m_position = nullptr;
        buildTop(), buildOptions(), buildTools(), buildColors(), buildLayers(), buildStatus();
        if (m_panel != Panel::None) buildPanel();
        geode::cocos::handleTouchPriorityWith(m_chrome, -601, true);
    }
    void buildTop() {
        auto const win = screen();
        float const y = win.height - kTop;
        box({0, y, win.width, kTop}, kPanel), box({0, y, win.width, .5f}, kLine);
        zone({0, y, win.width, kTop}, "", "");
        gradient2({0, y + kTop - 1.5f, win.width, 1.5f}, {kAccent.r, kAccent.g, kAccent.b, 255}, {kSoft.r, kSoft.g, kSoft.b, 255}, {1, 0});
        icon("studio", {13, y + kTop / 2}, 16, kAccent);
        float x = 25 + text("Studio", {25, y + kTop / 2}, kText, 0, 60, .62f) + 8;
        auto add = [&](char const* picture, std::string id, std::string tip, std::function<void()> f, bool can = true) { button({x, y + 2.5f, 17, 17}, picture, std::move(id), std::move(tip), std::move(f), false, can), x += 18; };
        auto gap = [&] { box({x + 2, y + 5, .5f, kTop - 10}, kLine), x += 5; };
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
        add("adjust", "Adjust", "Brightness, contrast, hue, blur and more", [this] { openPanel(Panel::Adjust); });
        add("vectors", "Trace", "Turn the pixels into smooth shapes", [this] { openPanel(Panel::Trace); });
        add("flip-x", "Flip", "Flip it left and right", [this] { change(Affine::scale(-1, 1)); });
        add("flip-y", "Flip down", "Flip it up and down", [this] { change(Affine::scale(1, -1)); });
        add("turn", "Turn", "Turn it by 90 degrees", [this] { change(Affine::turn(kPi / 2)); });
        add("crop", "Crop", "Make the canvas as small as what is on it", [this] {
            auto const b = content(m_canvas.shown);
            if (b.empty()) return say("The canvas is empty");
            m_corner = m_corner + CCPoint{b.x0 * m_doc.unit, -b.y0 * m_doc.unit};
            crop(m_doc, b), commit();
        });
        button({win.width - 21, y + 2.5f, 17, 17}, "close", "Close", "Back to the editor, your drawing stays (Esc)", [this] { leave(); });
        float const w = std::min(78.f, win.width - 24 - x);
        CCRect const put{win.width - 25 - w, y + 3, w, kTop - 7};
        rounded(put, kAccent);
        icon("place", {put.getMinX() + 9, put.getMidY()}, 10, {255, 255, 255});
        text("Place in level", {put.getMinX() + 17, put.getMidY()}, {255, 255, 255}, 0, w - 21, .5f);
        zone(put, "Place in level", "Turn the drawing into objects", [this](CCPoint) { openPanel(Panel::Place); });
    }
    void buildOptions() {
        auto const win = screen();
        float const y = win.height - kTop - kOptions, h = 13, py = y + 3;
        box({0, y, win.width, kOptions}, {34, 32, 40}), box({0, y, win.width, .5f}, kLine);
        zone({0, y, win.width, kOptions}, "", "");
        auto const& tool = kTools[static_cast<int>(s_o.tool)];
        icon(tool.icon, {12, y + kOptions / 2}, 11, kAccent);
        float x = 21 + text(tool.name, {21, y + kOptions / 2}, kText, 0, 80) + 10;
        auto slide = [&](char const* name, float& v, float lo, float hi, bool percent = false, float w = 74, bool curved = false) {
            float const part = (v - lo) / (hi - lo);
            slider({x, py, w, h}, name, percent ? fmt::format("{:.0f}%", v * 100) : shorter(v), curved ? std::sqrt(part) : part, [&v, lo, hi, percent, curved](float p) { float const now = lo + (hi - lo) * (curved ? p * p : p); v = percent ? std::round(now * 100) / 100 : std::round(now); });
            x += w + 4;
        };
        auto toggle = [&](char const* name, bool& v, char const* tip, float w = 40) { textButton({x, py, w, h}, name, tip, [&v] { v = !v; }, v), x += w + 4; };
        switch (s_o.tool) {
            case Tool::Brush: case Tool::Eraser:
                slide("Size", s_o.size, 1, 200, false, 84, true), slide("Hardness", s_o.hardness, 0, 1, true), slide("Opacity", s_o.opacity, .05f, 1, true);
                toggle("Mirror", s_o.mirror, "Draws the same on the other side");
                break;
            case Tool::Bucket: case Tool::Wand: slide("Tolerance", s_o.tolerance, 0, 1, true, 90); break;
            case Tool::Gradient: toggle("Round", s_o.round, "From the middle to the outside"); break;
            case Tool::Star: {
                slider({x, py, 74, h}, "Corners", std::to_string(s_o.corners), (s_o.corners - 3) / 17.f, [](float p) { s_o.corners = 3 + static_cast<int>(std::lround(p * 17)); }), x += 78;
                slide("Inner", s_o.inner, .1f, 1, true);
                [[fallthrough]];
            }
            case Tool::Rect: case Tool::Ellipse:
                toggle("Fill", s_o.fill, "Filled with the first color", 30), toggle("Outline", s_o.outline, "Around it, with the second color");
                if (s_o.outline) slide("Width", s_o.width, 1, 60, false, 74, true);
                break;
            case Tool::Line: case Tool::Pen: slide("Width", s_o.width, 1, 60, false, 74, true); break;
            case Tool::Text: {
                input({x, py, 110, h}, s_o.text, "Your text", [](std::string const& s) { s_o.text = s; }), x += 114;
                auto const n = static_cast<int>(fonts().size());
                auto next = [this, n](int by) { if (n) s_o.font = (font() + by + n) % n; };
                textButton({x, py, 12, h}, "<", "Font before", [next] { next(-1); }), x += 14;
                rounded({x, py, 84, h}, kDark);
                text(n ? fonts()[font()] : "no fonts", {x + 42, py + h / 2}, kText, .5f, 78), x += 86;
                textButton({x, py, 12, h}, ">", "Next font", [next] { next(1); }), x += 16;
                slide("Size", s_o.textSize, 6, 300, false, 66, true);
                toggle("B", s_o.bold, "Bold", 14), toggle("I", s_o.italic, "Italic", 14);
                if (win.width - x > 60) toggle("Outline", s_o.outline, "Around it, with the second color", 36);
                break;
            }
            case Tool::Move:
                if (auto s = chosen()) {
                    textButton({x, py, 44, h}, "Recolor", "Gives it the first color, its outline the second", [this] { if (auto s = chosen(); s && usable()) s->fill = color(0), s->stroke = s->filled ? color(1) : color(0), commit(); }), x += 48;
                    if (s->closed) textButton({x, py, 36, h}, "Fill", "Filled", [this] { if (auto s = chosen(); s && usable()) s->filled = !s->filled, s->stroked |= !s->filled, commit(); }, s->filled), x += 40;
                    textButton({x, py, 40, h}, "Outline", "With an outline", [this] { if (auto s = chosen(); s && usable()) s->stroked = !s->stroked, s->filled |= !s->stroked && s->closed, s->stroked |= !s->closed, commit(); }, s->stroked), x += 44;
                    if (s->stroked) slider({x, py, 74, h}, "Width", shorter(s->width), std::sqrt(s->width / 60), [this](float p) { if (auto s = chosen()) s->width = std::max(.5f, std::round(p * p * 60)), redrawLayer(m_doc.active); }, "", [this] { commit(); }), x += 78;
                    break;
                }
                [[fallthrough]];
            default: text(tool.help, {x, y + kOptions / 2}, kFaint, 0, win.width - x - 8, .46f);
        }
    }
    void buildTools() {
        float const top = screen().height - kTop - kOptions;
        box({0, kStatus, kLeft, top - kStatus}, kPanel), box({kLeft - .5f, kStatus, .5f, top - kStatus}, kLine);
        zone({0, kStatus, kLeft, top - kStatus}, "", "");
        for (size_t i = 0; i < std::size(kTools); i++) {
            auto const& t = kTools[i];
            char const key = static_cast<char>(t.key);
            button({3.f + i % 2 * 20.5f, top - 23 - static_cast<float>(i / 2) * 21, 19.5f, 19.5f}, t.icon, t.name, fmt::format("{} ({})\n{}", t.name, key, t.help), [this, i] { setTool(static_cast<Tool>(i)); }, static_cast<int>(s_o.tool) == static_cast<int>(i));
        }
        // the two colors
        float const y = top - 23 - 7 * 21 - 12;
        for (int i : {1, 0}) {
            CCRect const at = i ? CCRect{20, y - 10, 19, 19} : CCRect{7, y, 19, 19};
            rounded({at.origin.x - 1.2f, at.origin.y - 1.2f, 21.4f, 21.4f}, i == s_o.picked ? ccColor3B{255, 255, 255} : kLine);
            rounded(at, rgb(color(i)));
            zone(at, i ? "Second color" : "First color", i ? "Second color: outlines and the end of gradients (X swaps them)" : "First color: brushes and filling (X swaps them)", [this, i](CCPoint) { s_o.picked = i, m_build = true; });
        }
        float const dim = y - 30;
        if (dim > kStatus + 4) {
            icon("level", {9, dim + 5}, 9, kFaint);
            CCRect const at{17, dim + 2, 25, 6};
            rounded(at, kDark), rounded({at.origin.x, at.origin.y, std::max(4.f, 25 * (1 - s_o.dim)), 6}, kSoft);
            auto set = [this](CCPoint p) { s_o.dim = 1 - std::clamp(p.x / 25, 0.f, 1.f), m_build = true; };
            zone(at, "Level", "How much of the level you see behind it", set, set);
        }
    }
    void buildColors() {
        float const x = screen().width - kRight + 6, top = screen().height - kTop - kOptions, w = kRight - 12;
        box({x - 6, kStatus, kRight, top - kStatus}, kPanel), box({x - 6, kStatus, .5f, top - kStatus}, kLine);
        zone({x - 6, kStatus, kRight, top - kStatus}, "", "");
        auto& c = s_o.color[s_o.picked];
        auto& alpha = s_o.alpha[s_o.picked];
        CCRect const sv{x, top - 66, w, 61};
        auto const hue = toColor({c.h, 1, 1});
        gradient2(sv, {255, 255, 255, 255}, {hue.r, hue.g, hue.b, 255}, {1, 0});
        gradient2(sv, {0, 0, 0, 0}, {0, 0, 0, 255}, {0, -1});
        auto ring = [&](CCPoint at, float r) { for (auto [size, shade] : {std::pair{r, ccColor3B{20, 20, 20}}, {r - 1, {255, 255, 255}}, {r - 2, rgb(toColor(c))}}) rounded({at.x - size, at.y - size, 2 * size, 2 * size}, shade, 255, size / 20); };
        ring(sv.origin + CCPoint{c.s * w, c.v * sv.size.height}, 4);
        auto setSv = [this, &c, sv](CCPoint p) { c.s = std::clamp(p.x / sv.size.width, 0.f, 1.f), c.v = std::clamp(p.y / sv.size.height, 0.f, 1.f), m_build = true; };
        zone(sv, "Color", "", setSv, setSv);
        float y = sv.getMinY() - 11;
        for (int i = 0; i < 6; i++) { auto const a = toColor({i * 60.f, 1, 1}), b = toColor({i * 60.f + 60, 1, 1}); gradient2({x + w / 6 * i, y, w / 6, 8}, {a.r, a.g, a.b, 255}, {b.r, b.g, b.b, 255}, {1, 0}); }
        auto mark = [&](float part, float at) { box({x + part * w - 1.5f, at - 1, 3, 10}, {20, 20, 20}), box({x + part * w - .75f, at - .5f, 1.5f, 9}, {255, 255, 255}); };
        mark(c.h / 360, y);
        auto setHue = [this, &c, w](CCPoint p) { c.h = std::clamp(p.x / w, 0.f, .9999f) * 360, m_build = true; };
        zone({x, y - 1, w, 10}, "Hue", "Hue", setHue, setHue);
        y -= 11;
        for (int i = 0; i < 38; i++) box({x + i * w / 38, y + (i % 2) * 4.f, w / 38, 4}, {90, 88, 100}); // see-through
        auto const full = toColor(c);
        gradient2({x, y, w, 8}, {full.r, full.g, full.b, 0}, {full.r, full.g, full.b, 255}, {1, 0});
        mark(alpha, y);
        auto setAlpha = [this, &alpha, w](CCPoint p) { alpha = std::clamp(std::round(p.x / w * 20) / 20, .05f, 1.f), m_build = true; };
        zone({x, y - 1, w, 10}, "Alpha", fmt::format("Opacity: {:.0f}%", alpha * 100), setAlpha, setAlpha);
        y -= 16;
        rounded({x, y, 20, 12}, rgb(full));
        input({x + 23, y, 48, 12}, fmt::format("{:02X}{:02X}{:02X}", full.r, full.g, full.b), "Hex", [&c](std::string const& s) { if (auto v = cc3bFromHexString(s, true)) c = toHsv({v.unwrap().r, v.unwrap().g, v.unwrap().b}); }, 7);
        textButton({x + 74, y, w - 74, 12}, "Swap", "Swap the two colors (X)", [] { std::swap(s_o.color[0], s_o.color[1]), std::swap(s_o.alpha[0], s_o.alpha[1]); });
        static constexpr uint32_t swatches[] = {0x000000, 0x5A5A66, 0xB4B4C0, 0xFFFFFF, 0xE84E96, 0xFF8FBE, 0x966EEB, 0x5B3FC4, 0x3A6BFF, 0x4CC9F0, 0x35E08C, 0x1F9D55, 0xFFD050, 0xFF9F1C, 0xE5383B, 0x7A1F1F};
        y -= 11;
        for (int i = 0; i < 16; i++) {
            Color const k{static_cast<uint8_t>(swatches[i] >> 16), static_cast<uint8_t>(swatches[i] >> 8), static_cast<uint8_t>(swatches[i])};
            CCRect const at{x + i * w / 16, y, w / 16 - 1, 8};
            box(at, rgb(k)), zone(at, fmt::format("swatch {}", i), "", [this, &c, k](CCPoint) { c = toHsv(k), m_build = true; });
        }
    }
    CCTexture2D* thumb(int i) {
        m_thumbs.resize(std::max(m_thumbs.size(), m_doc.layers.size()));
        if (!m_thumbs[i]) {
            auto const& from = m_canvas.look(m_doc, i);
            constexpr int w = 48, h = 32;
            float const k = std::max(static_cast<float>(from.w) / w, static_cast<float>(from.h) / h);
            Image tiny(w, h, {58, 56, 68});
            for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) for (int s = 0; s < 4; s++) { // four points of each
                float const px = (x + .25f + s % 2 * .5f - w / 2.f) * k + from.w / 2.f, py = (y + .25f + s / 2 * .5f - h / 2.f) * k + from.h / 2.f;
                blend(tiny.at(x, y), from.get(static_cast<int>(std::floor(px)), static_cast<int>(std::floor(py))), 1.f / (4 - s));
            }
            auto t = new CCTexture2D();
            t->initWithData(tiny.px.data(), kCCTexture2DPixelFormat_RGBA8888, w, h, {w, h});
            m_thumbs[i] = t, t->release();
        }
        return m_thumbs[i];
    }
    void buildLayers() {
        float const x = screen().width - kRight + 6, w = kRight - 12, top = screen().height - kTop - kOptions - 128;
        auto l = m_doc.layer();
        if (!l) return;
        box({x - 6, top, kRight, .5f}, kLine);
        float y = top - 15;
        slider({x, y, w - 14, 12}, "Opacity", fmt::format("{:.0f}%", l->opacity * 100), l->opacity, [this](float p) { m_doc.layer()->opacity = std::round(p * 20) / 20, redraw({0, 0, m_doc.w, m_doc.h}); }, "Of the chosen layer", [this] { commit(); });
        button({x + w - 12, y, 12, 12}, "glow", "Glow", "Glow: adds its light to what is behind it, like Blending", [this] { m_doc.layer()->glow = !m_doc.layer()->glow, commit(); }, l->glow);
        float const bottom = kStatus + 32, row = 19;
        int const fits = std::max(1, static_cast<int>((y - 3 - bottom) / row)), n = static_cast<int>(m_doc.layers.size());
        m_scroll = std::clamp(m_scroll, 0.f, static_cast<float>(std::max(0, n - fits)));
        y -= 3;
        rounded({x - 2, y - fits * row, w + 4, fits * row}, kDark);
        for (int k = 0; k < fits; k++) {
            int const i = n - 1 - k - static_cast<int>(m_scroll);
            if (i < 0) break;
            auto& layer = m_doc.layers[i];
            CCRect const at{x - 1, y - (k + 1) * row + .5f, w + 2, row - 1};
            if (i == m_doc.active) rounded(at, kAccent, 110);
            zone(at, fmt::format("layer {}", i), "", [this, i](CCPoint) { m_doc.active = i, m_shape = -1, m_build = true; });
            button({x, at.origin.y + 3, 12, 12}, layer.visible ? "eye" : "eye-off", fmt::format("eye {}", i), "Show or hide it", [this, i] { m_doc.layers[i].visible = !m_doc.layers[i].visible, commit(); });
            auto pic = CCSprite::createWithTexture(thumb(i));
            pic->setBlendFunc({GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA});
            pic->setScale(22 / pic->getContentWidth()), pic->setPosition({x + 25, at.getMidY()});
            m_chrome->addChild(pic);
            text(layer.name, {x + 39, at.getMidY()}, layer.visible ? kText : kFaint, 0, w - 66, .46f);
            icon(layer.vector ? "vectors" : "pixels", {x + w - 20, at.getMidY()}, 8, kFaint);
            button({x + w - 13, at.origin.y + 3, 12, 12}, layer.locked ? "lock" : "unlock", fmt::format("lock {}", i), "Lock it, so nothing changes it", [this, i] { m_doc.layers[i].locked = !m_doc.layers[i].locked, commit(); });
        }
        input({x - 2, bottom - 15, w + 4, 12}, l->name, "Name", [this](std::string const& s) { m_doc.layer()->name = s, m_history[m_now].layers[m_doc.active].name = s; }, 24);
        float at = x - 2;
        auto add = [&](char const* picture, char const* id, char const* tip, std::function<void()> f) { button({at, kStatus + 2, 14, 14}, picture, id, tip, std::move(f)), at += (w + 4) / 8; };
        add("pixels", "Add pixels", "New layer of pixels, for brushes", [this] { m_doc.add(nextName(false), false), m_shape = -1, commit(); });
        add("vectors", "Add shapes", "New layer of shapes, they stay sharp and can be changed later", [this] { m_doc.add(nextName(true), true), m_shape = -1, commit(); });
        add("copy", "Duplicate", "Duplicate the shape or the layer (Ctrl+J)", [this] { duplicate(); });
        add("up", "Up", "Bring the shape or the layer forward", [this] { raise(1); });
        add("down", "Down", "Send the shape or the layer back", [this] { raise(-1); });
        add("merge", "Merge", "Merge it with the layer below", [this] { mergeDown(); });
        add("mirror", "Mirror layer", "Mirror the layer at the middle of the canvas", [this] { if (usable()) move(*m_doc.layer(), {-1, 0, 0, 1, static_cast<float>(m_doc.w), 0}), commit(); });
        add("trash", "Delete", "Delete the layer", [this] { removeLayer(); });
    }
    void buildStatus() {
        auto const win = screen();
        box({0, 0, win.width, kStatus}, kDark), zone({0, 0, win.width, kStatus}, "", "");
        m_position = Label::create("", "chatFont.fnt");
        m_position->setAnchorPoint({0, .5f}), m_position->setPosition({6, kStatus / 2}), m_position->setScale(.45f), m_position->setColor(kFaint);
        m_chrome->addChild(m_position);
        text(fmt::format("{} x {} pixels = {} x {} blocks", m_doc.w, m_doc.h, shorter(m_doc.w * m_doc.unit / 30), shorter(m_doc.h * m_doc.unit / 30)), {win.width - 32, kStatus / 2}, kFaint, 1, 200, .45f);
        textButton({win.width - 28, 1.5f, 24, kStatus - 3}, "Fit", "Show all of the canvas (Ctrl+0)", [this] { fit(); });
    }
    void buildPanel() {
        auto const win = screen();
        zone({0, 0, win.width, win.height}, "", ""); // nothing behind it
        bool const aside = m_panel == Panel::Adjust || m_panel == Panel::Trace; // to see what it does
        float const w = 190, h = std::array{0.f, 112.f, 158.f, 100.f, 150.f}[static_cast<int>(m_panel)];
        CCRect const at{aside ? win.width - kRight - w - 8 : (win.width - w) / 2, aside ? win.height - kTop - kOptions - h - 8 : (win.height - h) / 2, w, h};
        if (!aside) box({0, 0, win.width, win.height}, {0, 0, 0}, 110);
        rounded({at.origin.x - 1, at.origin.y - 1, w + 2, h + 2}, kAccent, 255, .25f), rounded(at, kPanel, 255, .25f);
        float const x = at.origin.x + 8, inner = w - 16;
        float y = at.getMaxY() - 11;
        text(std::array{"", "New canvas", "Adjust", "Turn into shapes", "Place in level"}[static_cast<int>(m_panel)], {x, y}, kText, 0, inner, .62f);
        y -= 9;
        auto row = [&](char const* name, std::string const& shown, float value, std::function<void(float)> set, char const* tip = "") { y -= 16, slider({x, y, inner, 13}, name, shown, value, std::move(set), tip); };
        auto number = [&](char const* name, int& v, int lo, int hi, std::string const& unit, char const* tip = "", bool live = false) {
            row(name, std::to_string(v) + unit, std::sqrt(static_cast<float>(v - lo) / (hi - lo)), [this, &v, lo, hi, live](float p) { int const now = lo + static_cast<int>(std::lround(p * p * (hi - lo))); if (now != v) { v = now, m_count = true; if (live) preview(); } }, tip);
        };
        auto half = [&](char const* name, float& v) { row(name, fmt::format("{:+.0f}%", v * 100), v / 2 + .5f, [this, &v](float p) { float const now = std::round((p * 2 - 1) * 20) / 20; if (now != v) v = now, preview(); }); };
        switch (m_panel) {
            case Panel::New:
                number("Width", m_new.w, 1, 100, " blocks"), number("Height", m_new.h, 1, 60, " blocks"), number("Pixels per block", m_new.detail, 4, 120, "", "More is sharper. Shapes are always sharp in the level");
                y -= 9;
                text("Your drawing now gets replaced, save it if you need it", {x, y}, kFaint, 0, inner, .44f);
                break;
            case Panel::Adjust: {
                half("Brightness", m_adjust.brightness), half("Contrast", m_adjust.contrast), half("Saturation", m_adjust.saturation);
                row("Hue", fmt::format("{:+.0f}", m_adjust.hue), m_adjust.hue / 360 + .5f, [this](float p) { m_adjust.hue = std::round((p - .5f) * 72) * 5, preview(); });
                number("Blur", m_adjust.blur, 0, 40, "", "Only for pixels", true), number("Steps per color", m_adjust.levels, 0, 16, "", "Fewer steps look like a poster", true);
                y -= 16;
                textButton({x, y, inner / 2 - 2, 13}, "Invert", "Turns every color around", [this] { m_adjust.invert = !m_adjust.invert, preview(); }, m_adjust.invert);
                textButton({x + inner / 2 + 2, y, inner / 2 - 2, 13}, "Black and white", "No colors", [this] { m_adjust.gray = !m_adjust.gray, preview(); }, m_adjust.gray);
                break;
            }
            case Panel::Trace:
                number("Colors", m_trace.colors, 1, 48, "", "", true);
                row("Smoothness", fmt::format("{:.0f}%", m_trace.smooth / 3 * 100), m_trace.smooth / 3, [this](float p) { m_trace.smooth = std::round(p * 30) / 10, preview(); }, "Smoother also needs fewer objects");
                number("Smallest spot", m_trace.least, 1, 400, " pixels", "Smaller ones get left out", true);
                break;
            case Panel::Place: {
                auto& p = s_o.place;
                number("Pixel size", p.quality.cell, 1, 24, "", "Of pixel layers. Bigger ones need a lot fewer objects"), number("Colors", p.quality.colors, 2, 256, "", "Of every pixel layer. Fewer need fewer objects");
                y -= 16;
                static constexpr std::pair<int, char const*> layers[] = {{-5, "B5"}, {-3, "B4"}, {-1, "B3"}, {1, "B2"}, {3, "B1"}, {5, "T1"}, {7, "T2"}, {9, "T3"}, {11, "T4"}};
                auto now = std::find_if(std::begin(layers), std::end(layers), [&](auto& l) { return l.first == p.zLayer; });
                if (now == std::end(layers)) now = layers + 4, p.zLayer = now->first;
                float const third = (inner - 8) / 3;
                textButton({x, y, third, 13}, fmt::format("Z layer {}", now->second), "Click for the next one", [&p, now] { p.zLayer = layers[(now - layers + 1) % std::size(layers)].first; });
                textButton({x + third + 4, y, third, 13}, "Own group", "All of it gets a new group", [&p] { p.group = !p.group; }, p.group);
                textButton({x + 2 * third + 8, y, third, 13}, "High detail", "Hidden in low detail mode", [&p] { p.highDetail = !p.highDetail; }, p.highDetail);
                if (m_count) estimate();
                y -= 22;
                size_t const most = static_cast<size_t>(Mod::get()->getSettingValue<int64_t>("studio-max-objects"));
                text(thousands(m_pieces.size()) + " objects", {x + inner / 2, y}, m_pieces.size() > most ? ccColor3B{255, 170, 80} : ccColor3B{120, 235, 160}, .5f, inner, .8f);
                y -= 12;
                text(fmt::format("and {} color channel{}", channelsOf(m_pieces), channelsOf(m_pieces) == 1 ? "" : "s"), {x + inner / 2, y}, kFaint, .5f, inner, .48f);
                break;
            }
            default: break;
        }
        float const half2 = inner / 2 - 2;
        textButton({x, at.origin.y + 7, half2, 15}, "Cancel", "(Esc)", [this] { closePanel(false); });
        textButton({x + half2 + 4, at.origin.y + 7, half2, 15}, m_panel == Panel::New ? "Create" : m_panel == Panel::Place ? "Place it" : "Apply", "(Enter)", [this] { closePanel(true); }, true);
    }

    // == every frame

    void update(float dt) override {
        if (m_closing) return shut();
        if (m_pan && !m_held && mouse() != *m_pan && !m_pressed) { // the middle button gives no touches
            auto const at = mouse();
            if (s_o.tool != Tool::Hand && !m_space) objects()->setPosition(objects()->getPosition() + at - *m_pan), m_pan = at;
        }
        m_dim->setOpacity(static_cast<GLubyte>(s_o.dim * 255));
        auto const at = toScreen({0, 0}), to = toScreen({100, 0}) - at; // the canvas rotation of the editor turns it too
        m_world->setPosition(at);
        m_world->setScale(to.getLength() / 100);
        m_world->setRotation(-CC_RADIANS_TO_DEGREES(std::atan2(to.y, to.x)));
        if (std::exchange(m_build, false)) build();
        overlay();
        hover(dt);
    }
    void hover(float dt) {
        m_hover->clear();
        auto const at = mouse();
        Zone const* z = nullptr;
        for (size_t i = m_zones.size(); i-- && !z;) if (m_zones[i].at.containsPoint(at)) z = &m_zones[i];
        if (m_position) {
            auto const c = toCanvas(at);
            m_position->setText(fmt::format("{:.0f}%   {:.0f}, {:.0f}   {}", zoom() * 100, c.x, c.y, m_doc.layer() ? m_doc.layer()->name : ""));
        }
        std::string const id = z ? z->id : "";
        if (id != m_hovered) m_hovered = id, m_hoverTime = 0, removeTip();
        if (!z || id.empty()) return;
        if (!id.starts_with("layer") && z->at.size.height < 30) {
            CCPoint p[] = {z->at.origin, {z->at.getMaxX(), z->at.getMinY()}, {z->at.getMaxX(), z->at.getMaxY()}, {z->at.getMinX(), z->at.getMaxY()}};
            m_hover->drawPolygon(p, 4, {1, 1, 1, .08f}, 0, {0, 0, 0, 0});
        }
        if (m_held) { removeTip(); return; }
        if ((m_hoverTime += dt) > .45f && !m_keep && !z->tip.empty()) {
            auto l = Label::create(z->tip, "chatFont.fnt");
            l->setMaxWidth(320);
            l->setScale(.48f);
            CCSize const size = l->getScaledContentSize() + CCSize{10, 7};
            auto node = CCNode::create();
            for (auto [grow, c] : {std::pair{1.f, kLine}, {0.f, kDark}}) {
                auto b = NineSlice::create("square02b_001.png");
                b->setScaleMultiplier(.16f), b->setContentSize(size + CCSize{grow, grow}), b->setColor(c);
                node->addChild(b);
            }
            node->addChild(l);
            auto const win = screen();
            bool const above = z->at.getMinY() < 60;
            node->setPosition({std::clamp(z->at.getMidX(), size.width / 2 + 3, win.width - size.width / 2 - 3), above ? z->at.getMaxY() + size.height / 2 + 4 : z->at.getMinY() - size.height / 2 - 4});
            if (z->at.size.height > 15 && z->at.getMaxX() < kLeft) node->setPosition({kLeft + size.width / 2 + 4, std::max(z->at.getMidY(), size.height / 2 + kStatus + 3)}); // tools have it next to them
            addChild(node, 3);
            m_keep = node;
        }
    }
    void removeTip() { if (m_keep) m_keep->removeFromParent(), m_keep = nullptr; }

    void polyline(Loop const& l, bool closed, float width, ccColor4F c) {
        for (size_t i = 0; i + (closed ? 0 : 1) < l.size(); i++) m_over->drawSegment(toScreen(l[i]), toScreen(l[(i + 1) % l.size()]), width, c);
    }
    void overlay() {
        m_over->clear();
        ccColor4F const white{1, 1, 1, .95f}, dark{0, 0, 0, .6f}, pink{kAccent.r / 255.f, kAccent.g / 255.f, kAccent.b / 255.f, 1};
        Loop const edge{{0, 0}, {static_cast<float>(m_doc.w), 0}, {static_cast<float>(m_doc.w), static_cast<float>(m_doc.h)}, {0, static_cast<float>(m_doc.h)}};
        polyline(edge, true, .9f, dark), polyline(edge, true, .4f, {1, 1, 1, .5f});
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
#endif

} // namespace studio
