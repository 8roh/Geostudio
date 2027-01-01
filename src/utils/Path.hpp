#pragma once

#include <Geode/utils/file.hpp>
#include <filesystem>

// Geode has its own paths since version 6, they are always UTF-8
namespace be {
    inline std::string utf8(std::filesystem::path const& path) {
        auto const str = path.u8string();
        return { str.begin(), str.end() };
    }
    inline std::filesystem::path stdPath(asp::fs::Path const& path) {
        auto const str = path.string();
        return std::u8string(str.begin(), str.end());
    }
}
