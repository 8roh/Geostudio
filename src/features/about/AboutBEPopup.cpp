#include "AboutBEPopup.hpp"
#include "ChangelogPopup.hpp"
#include <Geode/ui/GeodeUI.hpp>
#include <Geode/ui/MDTextArea.hpp>
#include <Geode/binding/ButtonSprite.hpp>
#include <Geode/utils/web.hpp>
#include "settings/SettingsPopup.hpp"

struct Dev {
    const char* name;
    std::initializer_list<std::pair<const char*, const char*>> links;

    CCNode* create(AboutBEPopup* popup, bool big) const {
        auto node = CCNode::create();
        node->setContentSize({ links.size() * 25.f + 25, 50 });
        node->setAnchorPoint({ .5f, .5f });

        auto label = CCLabelBMFont::create(name, "bigFont.fnt");
        label->limitLabelWidth(node->getContentSize().width, .5f, .1f);
        node->addChildAtPosition(label, Anchor::Top, ccp(0, big ? -15 : -5));

        auto menu = CCMenu::create();
        menu->setContentSize(node->getContentSize() * ccp(1, 0.5));
        menu->ignoreAnchorPointForPosition(false);
        menu->setAnchorPoint({ .5f, 0 });
        menu->setScale(big ? .8f : 1.f);

        for (auto link : links) {
            auto spr = CCSprite::createWithSpriteFrameName(link.first);
            auto btn = CCMenuItemSpriteExtra::create(
                spr, popup, menu_selector(AboutBEPopup::onDevLink)
            );
            btn->setUserObject(CCString::create(link.second));
            menu->addChild(btn);
        }
        menu->setLayout(RowLayout::create());

        node->addChildAtPosition(menu, Anchor::Bottom);

        return node;
    }
};

bool AboutBEPopup::init() {
    if (!Popup::init(358, 270, "GJ_square02.png"))
        return false;

    m_noElasticity = true;

    this->setTitle("About Geostudio");
    this->addCorners(Corner::Blue, Corner::Gold);

    auto developedBy = CCLabelBMFont::create("Developed by", "goldFont.fnt");
    developedBy->setScale(.7f);
    m_mainLayer->addChildAtPosition(developedBy, Anchor::Center, ccp(0, 90));

    auto dev = Dev {
        .name = "8ro",
        .links = { { "geode.loader/github.png", "https://github.com/8roh" } }
    }.create(this, true);
    m_mainLayer->addChildAtPosition(dev, Anchor::Center, ccp(0, 60));

    // Nearly all of this mod is the work of these people

    auto credits = CCLabelBMFont::create("Built on BetterEdit by HJfod and Tinker by Alphalaneous", "goldFont.fnt");
    credits->limitLabelWidth(325, .6f, .1f);
    m_mainLayer->addChildAtPosition(credits, Anchor::Center, ccp(0, 20));

    auto devs = CCNode::create();
    devs->setContentSize({ 325, 90 });
    devs->setAnchorPoint({ .5f, .5f });
    for (auto dev : {
        Dev { .name = "HJfod", .links = {
            { "geode.loader/github.png", "https://github.com/hjfod" },
            { "gj_ytIcon_001.png", "https://youtube.com/hjfod" },
            { "geode.loader/gift.png", "https://ko-fi.com/hjfod" },
        } },
        Dev { .name = "Alphalaneous", .links = {
            { "geode.loader/github.png", "https://github.com/Alphalaneous" },
            { "gj_twIcon_001.png", "https://twitter.com/Alphalaneous" },
        } },
        Dev { .name = "ninXout", .links = { { "geode.loader/github.png", "https://github.com/ninXout" } } },
        Dev { .name = "TheSillyDoggo", .links = { { "geode.loader/github.png", "https://github.com/TheSillyDoggo" } } },
        Dev { .name = "Fleym", .links = { { "geode.loader/github.png", "https://github.com/Fleeym" } } },
        Dev { .name = "CattoDev", .links = { { "gj_ytIcon_001.png", "https://youtube.com/@CattoGD" } } },
        Dev { .name = "Mat", .links = { { "geode.loader/github.png", "https://github.com/matcool" } } },
    }) {
        auto label = dev.create(this, false);
        label->setLayoutOptions(AxisLayoutOptions::create()->setScaleLimits(.1f, .65f));
        devs->addChild(label);
    }
    devs->setLayout(
        RowLayout::create()
            ->setCrossAxisOverflow(true)
            ->setGap(14.f)
    );
    m_mainLayer->addChildAtPosition(devs, Anchor::Center, ccp(0, -12));

    // actions

    auto menu = CCMenu::create();
    menu->setContentSize({ 325, 100 });
    menu->ignoreAnchorPointForPosition(false);

    for (auto pair : std::initializer_list<std::tuple<const char*, const char*, SEL_MenuHandler>> {
        { "report-bug-btn", "Report a Bug", menu_selector(AboutBEPopup::onReportBug) },
        { "suggest-btn", "Suggest a Feature", menu_selector(AboutBEPopup::onSuggestFeature) },
        { "changelog-btn", "Changelog", menu_selector(AboutBEPopup::onChangelog) },
        { "special-thanks-btn", "Special Thanks", menu_selector(AboutBEPopup::onSpecialThanks) },
    }) {
        auto spr = ButtonSprite::create(std::get<1>(pair), "goldFont.fnt", "GJ_button_05.png", .8f);
        spr->setScale(.55f);
        auto btn = CCMenuItemSpriteExtra::create(spr, this, std::get<2>(pair));
        btn->setID(std::get<0>(pair));
        menu->addChild(btn);
    }

    menu->setLayout(RowLayout::create()->setGrowCrossAxis(true));
    m_mainLayer->addChildAtPosition(menu, Anchor::Center, ccp(0, -60));

    auto linksMenu = CCMenu::create();
    linksMenu->setAnchorPoint({ .5f, .0f });
    linksMenu->setContentSize({ 80, 20 });
    linksMenu->setScale(.8f);

    auto ghBtn = CCMenuItemSpriteExtra::create(
        CCSprite::createWithSpriteFrameName("geode.loader/github.png"),
        this, menu_selector(AboutBEPopup::onDevLink)
    );
    ghBtn->setUserObject(CCString::create("https://github.com/8roh/geostudio"));
    linksMenu->addChild(ghBtn);

    linksMenu->setLayout(RowLayout::create());
    m_mainLayer->addChildAtPosition(linksMenu, Anchor::Bottom, ccp(0, 7));

    auto optionsBtn = CCMenuItemSpriteExtra::create(
        CCSprite::createWithSpriteFrameName("GJ_optionsBtn02_001.png"),
        this, menu_selector(AboutBEPopup::onSettings)
    );
    optionsBtn->setID("settings"_spr);
    m_buttonMenu->addChildAtPosition(optionsBtn, Anchor::TopRight, ccp(-3, -3));

    return true;
}

void AboutBEPopup::onSuggestFeature(CCObject*) {
    createQuickPopup(
        "Suggest a Feature",
        "If you have an idea for a new Geostudio feature, please open an "
        "Issue on the <cy>Github</c>!\n\n"
        "Note that you need a <cb>Github Account</c> to post Issues.",
        "Cancel", "Open Github",
        340.f,
        [](auto, bool btn2) {
            if (btn2) {
                web::openLinkInBrowser("https://github.com/8roh/geostudio/issues/new");
            }
        }
    );
}

void AboutBEPopup::onReportBug(CCObject*) {
    createQuickPopup(
        "Report a Bug",
        "If you have encountered a bug with Geostudio, please open an "
        "Issue on the <cy>Github</c>!\n\n"
        "Note that you need a <cb>Github Account</c> to post Issues.",
        "Cancel", "Open Github",
        340.f,
        [](auto, bool btn2) {
            if (btn2) {
                web::openLinkInBrowser("https://github.com/8roh/geostudio/issues/new");
            }
        }
    );
}

void AboutBEPopup::onChangelog(CCObject*) {
    ChangelogPopup::create()->show();
}
void AboutBEPopup::onSettings(CCObject*) {
    tinker::ui::SettingsPopup::create(false)->show();
}
void AboutBEPopup::onSpecialThanks(CCObject*) {
    SpecialThanksPopup::create()->show();
}
void AboutBEPopup::onDevLink(CCObject* sender) {
    auto link = static_cast<CCString*>(static_cast<CCNode*>(sender)->getUserObject())->getCString();
    web::openLinkInBrowser(link);
}

AboutBEPopup* AboutBEPopup::create() {
    auto ret = new AboutBEPopup();
    if (ret && ret->init()) {
        ret->autorelease();
        return ret;
    }
    CC_SAFE_DELETE(ret);
    return nullptr;
}

bool SpecialThanksPopup::init() {
    if (!Popup::init(280, 210, "GJ_square01.png"))
        return false;

    auto specialThanks = 
        "## Donators of BetterEdit <3\n\n"
        " * <cp>Alphalaneous</c>\n"
        " * <cg>KontrollFreek</c>\n"
        " * <cp>Aikoyori</c>\n"
        " * <cg>Waaffel</c>\n"
        " * <cp>Rayden</c>\n"
        " * <cg>TDP9</c>\n"
        " * <cp>Olly</c>\n"
        " * <cg>SeeBeyond</c>\n"
        " * <cp>Brittank88</c>\n"
        "## Programming help <3\n\n"
        " * <cl>Mat</c>\n"
        " * <co>Camila</c>\n"
        " * <cl>Brittank88</c>\n"
        " * <co>Alphalaneous</c>\n"
        " * <cl>The Bearodactyl</c>\n"
        "## Tinker <3\n\n"
        " * <cp>Alphalaneous</c>\n"
        " * <cg>StarryDawn72</c>\n"
        " * <cp>TerminumGD</c>\n"
        "## Other thanks <3\n\n"
        " * <cr>TWICE - Scientist MV</c> & <cr>TWICE - What is Love? MV</c>\n"
        " * <cy>RobTop</c>\n"
        " * [And you!](https://www.youtube.com/watch?v=4TnAKurylA8)\n";

    auto textArea = MDTextArea::create(specialThanks, ccp(250, 170));
    m_mainLayer->addChildAtPosition(textArea, Anchor::Center);

    this->addCorners(Corner::Gold, Corner::Gold);

    return true;
}

SpecialThanksPopup* SpecialThanksPopup::create() {
    auto ret = new SpecialThanksPopup();
    if (ret && ret->init()) {
        ret->autorelease();
        return ret;
    }
    CC_SAFE_DELETE(ret);
    return nullptr;
}
