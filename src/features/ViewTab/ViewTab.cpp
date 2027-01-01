#include <Geode/modify/EditorUI.hpp>
#include <Geode/modify/DrawGridLayer.hpp>
#include <Geode/modify/LevelEditorLayer.hpp>
#include <Geode/binding/CCMenuItemSpriteExtra.hpp>
#include <Geode/binding/ButtonSprite.hpp>
#include <Geode/binding/EditButtonBar.hpp>
#include <Geode/binding/GameManager.hpp>
#include <Geode/utils/cocos.hpp>
#include <utils/BEMenuItemToggler.hpp>
#include <utils/Editor.hpp>
#include <alphalaneous.editortab_api/API.hpp>

using namespace geode::prelude;

struct $modify(ViewTabUI, EditorUI) {
    ButtonSprite* createViewToggleSpr(const char* frame, bool selected) {
        auto top = CCSprite::createWithSpriteFrameName(frame);
        return ButtonSprite::create(
            top, 50, 0, 50, .8f, true, (selected ? "GJ_button_02.png" : "GJ_button_01.png"), true, 1.f
        );
    }
    BEMenuItemToggler* createViewToggle(
        const char* frame,
        std::function<bool()> get,
        std::function<void(bool)> set,
        std::function<bool()> shouldEnable = nullptr
    ) {
        auto off = createViewToggleSpr(frame, false);
        auto on  = createViewToggleSpr(frame, true);
        auto toggler = BEMenuItemToggler::create(off, on, get, set, shouldEnable);
        return toggler;
    }
    BEMenuItemToggler* createViewToggleMSV(
        const char* frame, const char* modSavedValue,
        bool defaultValue = false, std::function<bool()> shouldEnable = nullptr
    ) {
        return this->createViewToggle(
            frame,
            [modSavedValue, defaultValue]() {
                return Mod::get()->template getSavedValue<bool>(modSavedValue, defaultValue);
            },
            [modSavedValue](bool enabled) {
                Mod::get()->setSavedValue(modSavedValue, enabled);
                static_cast<ViewTabUI*>(EditorUI::get())->updateViewTab();
            },
            shouldEnable
        );
    }
    BEMenuItemToggler* createViewToggleMS(
        const char* frame, const char* modSettingKey,
        std::function<bool()> shouldEnable = nullptr
    ) {
        return this->createViewToggle(
            frame,
            [modSettingKey]() { return Mod::get()->getSettingValue<bool>(modSettingKey); },
            [modSettingKey](bool enabled) {
                Mod::get()->setSettingValue(modSettingKey, enabled);
                static_cast<ViewTabUI*>(EditorUI::get())->updateViewTab();
            },
            shouldEnable
        );
    }

    void updateViewTab() {
        auto tab = alpha::editor_tabs::getTab("view"_spr);
        if (!tab || !tab->getNode()) return;
        for (auto toggle : CCArrayExt<BEMenuItemToggler*>(tab->getNode()->getItems())) {
            toggle->updateState();
        }
    }

    $override
    bool init(LevelEditorLayer* lel) {
        if (!EditorUI::init(lel))
            return false;
        
        if (!Mod::get()->template getSettingValue<bool>("view-menu")) {
            return true;
        }

        {
            // Only what the View tab of GD 2.2091 doesn't have
            std::vector<Ref<CCNode>> btns;

            // For some reason using a class that inherits from CCMenuItemToggler 
            // for the view toggles was causing super weird crashes, so will have 
            // to make due with this :/

            btns.push_back(this->createViewToggleMSV("v-position-line.png"_spr, "pos-line"));
            btns.push_back(this->createViewToggleMSV("v-dash-lines.png"_spr, "show-dash-lines"));

            // todo: toggling any of these currently does not update the rest of the buttons
            auto indToggle = this->createViewToggleMS("v-indicators.png"_spr, "trigger-indicators");
            btns.push_back(indToggle);
            btns.push_back(this->createViewToggleMSV(
                "v-indicators-trigger-to-trigger.png"_spr,
                "trigger-indicators-trigger-to-trigger",
                false,
                [indToggle] { return indToggle->isToggled(); }
            ));
            // todo: show this one as disabled if there are too many objects
            auto showAll = this->createViewToggleMSV(
                "v-indicators-all.png"_spr,
                "trigger-indicators-show-all",
                false,
                [indToggle] { return indToggle->isToggled(); }
            );
            btns.push_back(showAll);
            btns.push_back(this->createViewToggleMSV(
                "v-indicators-cluster-outline.png"_spr,
                "trigger-indicators-cluster-outlines",
                false,
                [indToggle, showAll] { return indToggle->isToggled() && showAll->isToggled(); }
            ));
            btns.push_back(this->createViewToggleMSV(
                "v-indicators-blocky.png"_spr,
                "trigger-indicators-blocky",
                false,
                [indToggle] { return indToggle->isToggled(); }
            ));
            auto mode = alpha::editor_tabs::getMode(alpha::editor_tabs::View);
            if (!mode) return true;
            auto tab = mode->createTab(
                "view"_spr, alpha::editor_tabs::EditorTab::create(std::span<Ref<CCNode>>(btns)),
                CCSprite::createWithSpriteFrameName("tab-view.png"_spr)
            );
            if (tab) {
                this->addEventListener(alpha::editor_tabs::Tab::SwitchTabEvent(tab), [this](bool shown) {
                    if (shown) this->updateViewTab();
                });
            }
        }

        this->addEventListener(
            KeybindSettingPressedEventV3(Mod::get(), "keybind-view-mode"),
            [=, this](Keybind const&, bool down, bool, double) {
                if (down && m_editorLayer->m_playbackMode == PlaybackMode::Not) {
                    alpha::editor_tabs::switchMode(alpha::editor_tabs::View);
                }
            }
        );

        this->updateViewTab();

        return true;
    }
};

class $modify(DrawGridLayer) {
    $override
    void draw() {
        bool origBool = m_editorLayer->m_previewMode;
        m_editorLayer->m_previewMode = Mod::get()->template getSavedValue<bool>("pos-line");
        DrawGridLayer::draw();
        m_editorLayer->m_previewMode = origBool;
    }
};

class $modify(LevelEditorLayer) {
    void updateOptions() {
        LevelEditorLayer::updateOptions();
        if (m_editorUI) static_cast<ViewTabUI*>(m_editorUI)->updateViewTab();
    }
};
