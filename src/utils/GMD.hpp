#pragma once

#include <Geode/Geode.hpp>
#include <Geode/binding/GJGameLevel.hpp>
#include <utils/Path.hpp>

// Levels as .gmd files. GMD-API would do this too, but there is none for GD 2.2091
namespace be::gmd {
    inline geode::Result<> save(GJGameLevel* level, std::filesystem::path const& path) {
        DS_Dictionary dict;
        level->encodeWithCoder(&dict);
        std::string data = dict.saveRootSubDictToString();
        if (data.empty()) {
            return geode::Err("the level has no data");
        }
        // First next to it, so that there is never half a file
        GEODE_UNWRAP(geode::utils::file::writeStringSafe(utf8(path), data).mapErr([](auto error) {
            return error.toString();
        }));
        return geode::Ok();
    }
    inline geode::Result<geode::Ref<GJGameLevel>> load(std::filesystem::path const& path) {
        GEODE_UNWRAP_INTO(auto data, geode::utils::file::readString(utf8(path)).mapErr([](auto error) {
            return error.toString();
        }));
        // Some have only the level, without the part around it
        if (data.starts_with("<d>")) {
            data = "<?xml version=\"1.0\"?><plist version=\"1.0\" gjver=\"2.0\"><dict><k>root</k>" + data + "</dict></plist>";
        }
        DS_Dictionary dict;
        if (data.find("<dict>") == std::string::npos || !dict.loadRootSubDictFromString(data)) {
            return geode::Err("this is not a level");
        }
        if (data.find("<k>root</k>") != std::string::npos) {
            dict.stepIntoSubDictWithKey("root");
        }
        geode::Ref<GJGameLevel> level = GJGameLevel::create();
        level->dataLoaded(&dict);
        level->m_isEditable = true;
        level->m_levelType = GJLevelType::Editor;
        return geode::Ok(level);
    }
}
