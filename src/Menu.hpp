#pragma once

#include <Geode/Geode.hpp>
#include <Geode/Bindings.hpp>

namespace bgb {

class BotMenu : public FLAlertLayer {
public:
    static BotMenu* create();
    static void toggle();
    static BotMenu* s_current;

    void keyBackClicked() override;
    void onExit() override;

protected:
    bool setup();
    void buildTabs();
    void showTab(int tab);
    void refresh(float dt = 0.f);
    void refreshFiles();

    CCMenuItemToggler* addToggle(cocos2d::CCNode* parent, char const* text, cocos2d::CCPoint pos, bool on, cocos2d::SEL_MenuHandler cb);
    CCMenuItemSpriteExtra* addButton(cocos2d::CCNode* parent, char const* text, cocos2d::CCPoint pos, cocos2d::SEL_MenuHandler cb, float scale = 0.6f);

    void onTab(cocos2d::CCObject* sender);
    void onRecord(cocos2d::CCObject*);
    void onPlay(cocos2d::CCObject*);
    void onStop(cocos2d::CCObject*);
    void onSave(cocos2d::CCObject*);
    void onLoad(cocos2d::CCObject*);
    void onPrevFile(cocos2d::CCObject*);
    void onNextFile(cocos2d::CCObject*);
    void onOpenFolder(cocos2d::CCObject*);
    void onSafeMode(cocos2d::CCObject* sender);
    void onSafeLabel(cocos2d::CCObject* sender);
    void onStatusLabel(cocos2d::CCObject* sender);
    void onDebugLog(cocos2d::CCObject* sender);
    void onOffsetMinus(cocos2d::CCObject*);
    void onOffsetPlus(cocos2d::CCObject*);
    void onClose(cocos2d::CCObject*);
    void onSimTest(cocos2d::CCObject*);

    void restartLevel();

    cocos2d::CCNode* m_tabMenus[3] = { nullptr, nullptr, nullptr };
    CCMenuItemSpriteExtra* m_tabButtons[3] = { nullptr, nullptr, nullptr };
    cocos2d::CCLabelBMFont* m_status = nullptr;
    cocos2d::CCLabelBMFont* m_fileLabel = nullptr;
    cocos2d::CCLabelBMFont* m_offsetLabel = nullptr;
    CCMenuItemToggler* m_safeToggle = nullptr;
    std::vector<std::string> m_files;
    int m_fileIndex = 0;
    int m_tab = 0;
};

} // namespace bgb
