// What the Studio needs from Windows
#pragma once
#include "core.hpp"

namespace studio {
std::vector<std::string> const& fonts(); // that have outlines, by name
// around 0, 0, `height` high. Nothing when that font can't draw any of it
std::optional<Shape> textShape(std::string const& text, std::string const& font, bool bold, bool italic, float height);
std::optional<Image> pictureFromClipboard();
}
