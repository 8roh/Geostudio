// Parts of a level that can be used again: copied, stamped, saved and repeated
#pragma once
#include <string>
#include <vector>

namespace structures {
void copied(std::string const& text); // for the list of what was copied
bool pasteAtMouse(std::string const& text, bool colors); // false when it has to go to the middle of the screen
void stamp(std::string const& text); // shows it at the mouse, every click places it
void toggle(); // the panel
bool saveSelected();
std::vector<std::pair<std::string, std::string>> saved(); // names and texts, the newest first
}
