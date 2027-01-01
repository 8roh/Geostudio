// The windows of Geostudio that are not about one tool
#pragma once
#include <string>

namespace pages {
void settings(std::string const& page = ""); // the page with that name, or the last one
void search(); // finds everything that can be done
}
