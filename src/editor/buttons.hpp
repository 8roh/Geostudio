// The buttons of the editor that have a new look, and that can be searched for
#pragma once
#include <Geode/Geode.hpp>
#include <look/look.hpp>

namespace editor {

struct Known { char const *menu, *id, // without a menu it can be anywhere
                    *icon, *name, *tip; int tint = 0; }; // the name below it, and what it says when the mouse is on it
inline constexpr Known kKnown[] = {
    {"undo-menu", "undo-button", "undo", "", "Undo (Ctrl+Z)"},
    {"undo-menu", "redo-button", "redo", "", "Redo (Ctrl+Shift+Z)"},
    {"undo-menu", "delete-button", "trash", "", "Delete (Delete)\nWhat is selected"},
    {"undo-menu", "hide-ui-button", "eye-off", "", "Hide the buttons"},
    {"undo-menu", "8ro.geostudio/studio-open", "studio", "", "Studio (Ctrl+Shift+P)\nDraw, and add pictures, shapes and text", 1},
    {"undo-menu", "8ro.geostudio/structures-open", "structures", "", "Structures (Ctrl+Shift+V)\nSave parts of your level, stamp and repeat them", 1},
    {"undo-menu", "8ro.geostudio/gap-tools-open", "gaps", "", "Gap Tools\nWhat TPS a gap needs, and the tightest ones", 1},
    {"settings-menu", "8ro.geostudio/search-open", "search", "", "Search everything (Ctrl+K)\nButtons, settings and structures", 1},
    {"settings-menu", "8ro.geostudio/settings-open", "palette", "", "Settings of Geostudio (Ctrl+,)\nThemes, and everything else", 1},
    {"settings-menu", "8ro.geostudio/group-summary", "groups", "", "Groups and item IDs\nAll that are used in this level"},
    {"settings-menu", "grid-controls-button", "grid", "", "Size of the grid"},
    {"settings-menu", "edit-tools-button", "tools", "", "More tools"},
    {"settings-menu", "settings-button", "gear", "", "Level settings"},
    {"settings-menu", "pause-button", "pause", "", "Pause (Esc)\nSave, play or leave"},
    {"playback-menu", "music-playback-button", "music", "", "Play the music"},
    {"playtest-menu", "playtest-button", "play", "", "Playtest (Enter)"},
    {"playtest-menu", "stop-playtest-button", "stop", "", "Stop the playtest"},
    {"zoom-menu", "zoom-in-button", "zoom-in", "", "Zoom in"},
    {"zoom-menu", "zoom-out-button", "zoom-out", "", "Zoom out"},
    {"link-menu", "enable-link-button", "link", "", "Link objects\nThen they get selected together"},
    {"editor-buttons-menu", "copy-button", "copy", "Copy", "Copy (Ctrl+C)", 1},
    {"editor-buttons-menu", "paste-button", "paste", "Paste", "Paste (Ctrl+V)\nWith the key it goes to the mouse", 1},
    {"editor-buttons-menu", "copy-paste-button", "duplicate", "Duplicate", "Duplicate (Ctrl+D)", 1},
    {"editor-buttons-menu", "edit-special-button", "more", "Special", "Edit special\nWhat only this kind of object has", 2},
    {"editor-buttons-menu", "edit-group-button", "groups", "Group", "Edit group\nGroups, layers and more", 2},
    {"editor-buttons-menu", "edit-object-button", "edit", "Object", "Edit object\nColors, or what a trigger does", 2},
    {"editor-buttons-menu", "copy-values-button", "look-copy", "Copy look", "Copy values\nColors, groups and the rest of an object"},
    {"editor-buttons-menu", "paste-state-button", "look-paste", "Paste look", "Paste state\nGroups, layers and the rest"},
    {"editor-buttons-menu", "paste-color-button", "drop", "Paste color", "Paste color"},
    {"editor-buttons-menu", "hsv-button", "hsv", "Color", "Color of what is selected"},
    {"editor-buttons-menu", "go-to-layer-button", "layer-go", "Go to layer", "Go to the layer of what is selected"},
    {"editor-buttons-menu", "deselect-button", "deselect", "Deselect", "Deselect (Alt+D)"},
    {"layer-menu", "all-layers-button", "first", "", "Show all layers"},
    {"layer-menu", "prev-layer-button", "left", "", "Layer before"},
    {"layer-menu", "next-layer-button", "right", "", "Next layer"},
    {"layer-menu", "8ro.geostudio/next-free-button", "last", "", "Next empty layer"},
    {"", "swipe-button", "swipe", "Swipe", "Swipe (T)\nDrag to select or to build more"},
    {"", "rotate-button", "turn", "Rotate", "Rotate (R)\nA ring to turn what is selected"},
    {"", "free-move-button", "move", "Move", "Free move (F)\nDrag what is selected"},
    {"", "snap-button", "magnet", "Snap", "Snap (G)\nMoved objects stay on the grid"},
    {"toolbar-categories-menu", "build-button", "build", "Build", "Build (1)\nPlace objects"},
    {"toolbar-categories-menu", "edit-button", "edit", "Edit", "Edit (2)\nMove, turn and scale them"},
    {"toolbar-categories-menu", "delete-button", "trash", "Delete", "Delete (3)\nRemove objects"},
    {"toolbar-categories-menu", "view-button", "eye", "View", "View (4)\nWhat the editor shows"},
};
inline cocos2d::CCMenuItem* find(EditorUI* ui, Known const& k) {
    if (!*k.menu) return geode::cast::typeinfo_cast<cocos2d::CCMenuItem*>(ui->getChildByIDRecursive(k.id));
    auto menu = ui->getChildByID(k.menu);
    return menu ? geode::cast::typeinfo_cast<cocos2d::CCMenuItem*>(menu->getChildByID(k.id)) : nullptr;
}

} // namespace editor
