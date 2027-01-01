
#include <Geode/modify/EditorPauseLayer.hpp>
#include <Geode/ui/BasedButtonSprite.hpp>
#include <Geode/binding/GameToolbox.hpp>
#include "AboutBEPopup.hpp"

using namespace geode::prelude;

class $modify(AboutBEPauseLayer, EditorPauseLayer) {
    $override
    bool init(LevelEditorLayer* lel) {
        if (!EditorPauseLayer::init(lel))
            return false;

        auto menu = this->getChildByID("top-menu");

        auto spr = CCSprite::createWithSpriteFrameName("be-button.png"_spr);
        spr->setScale(.7f);
        auto btn = CCMenuItemSpriteExtra::create(
            spr, this, menu_selector(AboutBEPauseLayer::onAbout)
        );
        btn->setID("about"_spr);
        menu->addChild(btn);
        menu->updateLayout();

        return true;
    }

    void onAbout(CCObject*) {
        AboutBEPopup::create()->show();
    }
};
