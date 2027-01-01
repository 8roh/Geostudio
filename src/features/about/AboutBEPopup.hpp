#pragma once

#include <Geode/DefaultInclude.hpp>
#include <utils/PopupWithCorners.hpp>

using namespace geode::prelude;

class AboutBEPopup : public PopupWithCorners {
protected:
    bool init() override;

public:
    static AboutBEPopup* create();

    void onSettings(CCObject*);
    void onReportBug(CCObject*);
    void onSuggestFeature(CCObject*);
    void onChangelog(CCObject*);
    void onSpecialThanks(CCObject*);
    void onDevLink(CCObject* sender);
};

class SpecialThanksPopup : public PopupWithCorners {
protected:
    bool init();

public:
    static SpecialThanksPopup* create();
};
