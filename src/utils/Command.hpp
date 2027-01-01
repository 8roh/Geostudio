// GD 2.2091 has 16 new ways to move objects before these, the SDK still has the old numbers. Read from the tags of the buttons in the game
#pragma once
#include <Geode/Enums.hpp>

namespace command {
inline constexpr auto FlipX = static_cast<EditCommand>(37), FlipY = static_cast<EditCommand>(38), RotateCW = static_cast<EditCommand>(39),
    RotateCW45 = static_cast<EditCommand>(41), RotateCCW45 = static_cast<EditCommand>(42), RotateSnap = static_cast<EditCommand>(44);
}
