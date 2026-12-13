#include "Menu.hpp"
#include "Bot.hpp"
#include "Sim.hpp"
#include "Jobs.hpp"

using namespace geode::prelude;

namespace bgb {

BotMenu* BotMenu::s_current = nullptr;

static constexpr float W = 420.f;
static constexpr float H = 300.f;

BotMenu* BotMenu::create() {
    auto ret = new BotMenu();
    if (ret->setup()) {
        ret->autorelease();
        return ret;
    }
    delete ret;
    return nullptr;
}

void BotMenu::toggle() {
    if (s_current) {
        s_current->onClose(nullptr);
        return;
    }
    if (auto menu = BotMenu::create()) {
        s_current = menu;
        menu->show();
    }
}

static CCLabelBMFont* makeLabel(char const* text, float scale, char const* font = "bigFont.fnt") {
    auto label = CCLabelBMFont::create(text, font);
    label->setScale(scale);
    return label;
}

bool BotMenu::setup() {
    if (!this->initWithColor({ 0, 0, 0, 150 })) return false;

    m_mainLayer = CCLayer::create();
    this->addChild(m_mainLayer);

    auto win = CCDirector::get()->getWinSize();
    CCPoint center = { win.width / 2, win.height / 2 };

    auto bg = CCScale9Sprite::create("GJ_square01.png", { 0.f, 0.f, 80.f, 80.f });
    bg->setContentSize({ W, H });
    bg->setPosition(center);
    m_mainLayer->addChild(bg);

    auto title = makeLabel("banana-GDBOT", 0.7f, "goldFont.fnt");
    title->setPosition(center + CCPoint(0.f, H / 2 - 20.f));
    m_mainLayer->addChild(title);

    m_buttonMenu = CCMenu::create();
    m_buttonMenu->setPosition(center);
    m_mainLayer->addChild(m_buttonMenu, 10);

    auto closeSpr = CCSprite::createWithSpriteFrameName("GJ_closeBtn_001.png");
    closeSpr->setScale(0.7f);
    auto closeBtn = CCMenuItemSpriteExtra::create(closeSpr, this, menu_selector(BotMenu::onClose));
    closeBtn->setPosition({ -W / 2 + 8.f, H / 2 - 8.f });
    m_buttonMenu->addChild(closeBtn);

    this->buildTabs();
    this->showTab(static_cast<int>(Mod::get()->getSavedValue<int64_t>("last-tab", 0)));

    this->setTouchEnabled(true);
    this->setKeypadEnabled(true);
    this->schedule(schedule_selector(BotMenu::refresh), 0.2f);
    this->refreshFiles();
    this->refresh();
    handleTouchPriority(this);
    return true;
}

CCMenuItemToggler* BotMenu::addToggle(CCNode* parent, char const* text, CCPoint pos, bool on, SEL_MenuHandler cb) {
    auto menu = static_cast<CCMenu*>(parent->getChildByTag(1));
    auto toggler = CCMenuItemToggler::createWithStandardSprites(this, cb, 0.55f);
    toggler->toggle(on);
    toggler->setPosition(pos);
    menu->addChild(toggler);
    auto label = makeLabel(text, 0.36f);
    label->setAnchorPoint({ 0.f, 0.5f });
    label->setPosition(pos + CCPoint(16.f, 0.f));
    parent->addChild(label);
    return toggler;
}

CCMenuItemSpriteExtra* BotMenu::addButton(CCNode* parent, char const* text, CCPoint pos, SEL_MenuHandler cb, float scale) {
    auto spr = ButtonSprite::create(text, "goldFont.fnt", "GJ_button_01.png", scale);
    auto btn = CCMenuItemSpriteExtra::create(spr, this, cb);
    btn->setPosition(pos);
    static_cast<CCMenu*>(parent->getChildByTag(1))->addChild(btn);
    return btn;
}

void BotMenu::buildTabs() {
    auto win = CCDirector::get()->getWinSize();
    CCPoint center = { win.width / 2, win.height / 2 };
    char const* names[4] = { "Bot", "Level Test", "Auto Solve", "Showcase" };
    for (int i = 0; i < 4; i++) {
        auto spr = ButtonSprite::create(names[i], "bigFont.fnt", "GJ_button_04.png", 0.38f);
        auto btn = CCMenuItemSpriteExtra::create(spr, this, menu_selector(BotMenu::onTab));
        btn->setTag(i);
        btn->setPosition({ (i - 1.5f) * 100.f, H / 2 - 48.f });
        m_buttonMenu->addChild(btn);
        m_tabButtons[i] = btn;

        auto node = CCNode::create(); // container; the tag 1 child menu holds the buttons
        node->setPosition(center);
        auto items = CCMenu::create();
        items->setPosition({ 0.f, 0.f });
        items->setTag(1);
        node->addChild(items, 5);
        m_mainLayer->addChild(node, 5);
        m_tabMenus[i] = node;
    }

    // ---------- Record / Play ----------
    auto t = m_tabMenus[0];
    m_status = makeLabel("", 0.42f);
    m_status->setPosition({ 0.f, 70.f });
    t->addChild(m_status);

    this->addButton(t, "Record", { -120.f, 40.f }, menu_selector(BotMenu::onRecord));
    this->addButton(t, "Play", { 0.f, 40.f }, menu_selector(BotMenu::onPlay));
    this->addButton(t, "Stop", { 120.f, 40.f }, menu_selector(BotMenu::onStop));

    auto prev = this->addButton(t, "<", { -170.f, 5.f }, menu_selector(BotMenu::onPrevFile), 0.5f);
    auto next = this->addButton(t, ">", { 170.f, 5.f }, menu_selector(BotMenu::onNextFile), 0.5f);
    (void)prev; (void)next;
    m_fileLabel = makeLabel("", 0.35f);
    m_fileLabel->setPosition({ 0.f, 5.f });
    t->addChild(m_fileLabel);

    this->addButton(t, "Load", { -120.f, -28.f }, menu_selector(BotMenu::onLoad));
    this->addButton(t, "Save", { 0.f, -28.f }, menu_selector(BotMenu::onSave));
    this->addButton(t, "Folder", { 120.f, -28.f }, menu_selector(BotMenu::onOpenFolder));

    auto& bot = Bot::get();
    m_safeToggle = this->addToggle(t, "Safe Mode", { -185.f, -62.f }, bot.userSafeMode(), menu_selector(BotMenu::onSafeMode));
    this->addToggle(t, "SAFE MODE label", { 10.f, -62.f }, bot.showSafeLabel(), menu_selector(BotMenu::onSafeLabel));
    this->addToggle(t, "Status label", { -185.f, -88.f }, bot.showStatusLabel(), menu_selector(BotMenu::onStatusLabel));
    this->addToggle(t, "Debug log", { 10.f, -88.f }, bot.debugLog(), menu_selector(BotMenu::onDebugLog));

    auto offTitle = makeLabel("Import frame offset:", 0.33f);
    offTitle->setAnchorPoint({ 0.f, 0.5f });
    offTitle->setPosition({ -195.f, -114.f });
    t->addChild(offTitle);
    this->addButton(t, "-", { 0.f, -114.f }, menu_selector(BotMenu::onOffsetMinus), 0.45f);
    m_offsetLabel = makeLabel("0", 0.4f);
    m_offsetLabel->setPosition({ 35.f, -114.f });
    t->addChild(m_offsetLabel);
    this->addButton(t, "+", { 70.f, -114.f }, menu_selector(BotMenu::onOffsetPlus), 0.45f);

    auto note = makeLabel("Safe Mode is always on while a macro plays.", 0.28f, "chatFont.fnt");
    note->setScale(0.55f);
    note->setPosition({ 0.f, -136.f });
    note->setColor({ 255, 220, 150 });
    t->addChild(note);

    // ---------- Level Test ----------
    auto lt = m_tabMenus[1];
    m_ltStatus = makeLabel("", 0.4f);
    m_ltStatus->setPosition({ 0.f, 72.f });
    lt->addChild(m_ltStatus);
    this->addButton(lt, "Analyze macro", { -90.f, 42.f }, menu_selector(BotMenu::onAnalyze), 0.55f);
    this->addButton(lt, "Stop", { 110.f, 42.f }, menu_selector(BotMenu::onAnalyzeStop), 0.55f);

    m_ltFps = makeLabel("", 0.33f);
    m_ltFps->setPosition({ -120.f, 10.f });
    lt->addChild(m_ltFps);
    this->addButton(lt, "-", { -185.f, 10.f }, menu_selector(BotMenu::onFpsMinus), 0.4f);
    this->addButton(lt, "+", { -55.f, 10.f }, menu_selector(BotMenu::onFpsPlus), 0.4f);
    m_ltThr = makeLabel("", 0.33f);
    m_ltThr->setPosition({ 95.f, 10.f });
    lt->addChild(m_ltThr);
    this->addButton(lt, "-", { 20.f, 10.f }, menu_selector(BotMenu::onThrMinus), 0.4f);
    this->addButton(lt, "+", { 175.f, 10.f }, menu_selector(BotMenu::onThrPlus), 0.4f);

    m_ltList = makeLabel("", 0.3f);
    m_ltList->setAlignment(kCCTextAlignmentCenter);
    m_ltList->setPosition({ 0.f, -36.f });
    lt->addChild(m_ltList);
    this->addButton(lt, "<", { -185.f, -36.f }, menu_selector(BotMenu::onFpPrev), 0.4f);
    this->addButton(lt, ">", { 185.f, -36.f }, menu_selector(BotMenu::onFpNext), 0.4f);

    auto& test = LevelTest::get();
    this->addToggle(lt, "Live FP counter", { -185.f, -88.f }, test.liveCounter(), menu_selector(BotMenu::onLiveCounter));
    this->addToggle(lt, "Death report", { 10.f, -88.f }, test.deathReport(), menu_selector(BotMenu::onDeathReport));
    m_ltDied = makeLabel("", 0.3f);
    m_ltDied->setPosition({ 0.f, -115.f });
    lt->addChild(m_ltDied);
    auto ltNote = makeLabel("Analyze needs a macro that beats the level (Bot tab).", 0.28f, "chatFont.fnt");
    ltNote->setScale(0.55f);
    ltNote->setColor({ 255, 220, 150 });
    ltNote->setPosition({ 0.f, -136.f });
    lt->addChild(ltNote);

    // ---------- Auto Solve ----------
    auto as = m_tabMenus[2];
    m_asStatus = makeLabel("", 0.4f);
    m_asStatus->setPosition({ 0.f, 72.f });
    as->addChild(m_asStatus);
    this->addButton(as, "Start", { -90.f, 42.f }, menu_selector(BotMenu::onSolveStart), 0.6f);
    this->addButton(as, "Stop", { 90.f, 42.f }, menu_selector(BotMenu::onSolveStop), 0.6f);
    m_asK = makeLabel("", 0.35f);
    m_asK->setPosition({ 0.f, 5.f });
    as->addChild(m_asK);
    this->addButton(as, "-", { -150.f, 5.f }, menu_selector(BotMenu::onKMinus), 0.45f);
    this->addButton(as, "+", { 150.f, 5.f }, menu_selector(BotMenu::onKPlus), 0.45f);
    m_asW = makeLabel("", 0.35f);
    m_asW->setPosition({ 0.f, -25.f });
    as->addChild(m_asW);
    this->addButton(as, "-", { -150.f, -25.f }, menu_selector(BotMenu::onWMinus), 0.45f);
    this->addButton(as, "+", { 150.f, -25.f }, menu_selector(BotMenu::onWPlus), 0.45f);
    auto asText = makeLabel("The bot moves many paths forward with the game's own physics\nand keeps the ones that survive. Fewer steps / more paths = smarter but slower.\nWhen solved, press Play or Save in the Bot tab.", 0.28f, "chatFont.fnt");
    asText->setScale(0.55f);
    asText->setAlignment(kCCTextAlignmentCenter);
    asText->setPosition({ 0.f, -62.f });
    as->addChild(asText);
    this->addButton(as, "Self-test", { -70.f, -110.f }, menu_selector(BotMenu::onSimTest), 0.4f);
    this->addButton(as, "Physics probe", { 70.f, -110.f }, menu_selector(BotMenu::onProbe), 0.4f);

    // ---------- Showcase ----------
    auto sc = m_tabMenus[3];
    auto scText = makeLabel("Plays the macro with the bot labels hidden.", 0.32f);
    scText->setPosition({ 0.f, 70.f });
    sc->addChild(scText);
    this->addButton(sc, "Play showcase", { 0.f, 35.f }, menu_selector(BotMenu::onShowcase), 0.6f);
    auto scText2 = makeLabel("Record it with OBS. The Record Video button comes next.\nTurn off the SAFE MODE label in the Bot tab for a clean video.", 0.28f, "chatFont.fnt");
    scText2->setScale(0.55f);
    scText2->setAlignment(kCCTextAlignmentCenter);
    scText2->setPosition({ 0.f, -20.f });
    sc->addChild(scText2);
}

void BotMenu::showTab(int tab) {
    if (tab < 0 || tab > 3) tab = 0;
    m_tab = tab;
    for (int i = 0; i < 4; i++) {
        m_tabMenus[i]->setVisible(i == tab);
        if (auto items = static_cast<CCMenu*>(m_tabMenus[i]->getChildByTag(1))) items->setEnabled(i == tab);
        if (m_tabButtons[i]) m_tabButtons[i]->setOpacity(i == tab ? 255 : 140);
    }
    Mod::get()->setSavedValue<int64_t>("last-tab", tab);
}

void BotMenu::onTab(CCObject* sender) {
    this->showTab(static_cast<CCNode*>(sender)->getTag());
}

void BotMenu::refresh(float) {
    auto& bot = Bot::get();
    auto& test = LevelTest::get();
    auto& solve = AutoSolve::get();
    if (m_ltStatus) m_ltStatus->setString(test.resultText().c_str());
    if (m_ltFps) m_ltFps->setString(fmt::format("{} FPS", test.fps()).c_str());
    if (m_ltThr) m_ltThr->setString(fmt::format("FP = {} frame{}", test.threshold(), test.threshold() == 1 ? "" : "s").c_str());
    if (m_ltList) {
        std::string text;
        if (test.fpList.empty()) text = "(no frame perfects yet)";
        else {
            int pages = static_cast<int>((test.fpList.size() + 3) / 4);
            if (m_fpPage >= pages) m_fpPage = 0;
            for (int i = m_fpPage * 4; i < std::min<int>(m_fpPage * 4 + 4, static_cast<int>(test.fpList.size())); i++) {
                auto const& e = test.events[test.fpList[i]];
                text += fmt::format("#{}  {:.1f}%   {:.2f} frames  (early {} / late {} steps)\n", i + 1, e.percent, test.windowFrames(e), e.early, e.late);
            }
        }
        m_ltList->setString(text.c_str());
        m_ltList->limitLabelWidth(330.f, 0.3f, 0.1f);
    }
    if (m_ltDied) {
        std::string text = "Most died: ";
        auto died = test.mostDied(test.levelKey);
        if (died.empty()) text += "-";
        for (auto const& [idx, n] : died) text += fmt::format("FP #{} ({}x)  ", idx, n);
        m_ltDied->setString(text.c_str());
    }
    if (m_asStatus) m_asStatus->setString(solve.running || solve.solved || solve.status != "Ready" ? solve.status.c_str() : "Ready");
    if (m_asK) m_asK->setString(fmt::format("Steps per decision: {}", solve.stepsPerDecision()).c_str());
    if (m_asW) m_asW->setString(fmt::format("Paths kept: {}", solve.beamWidth()).c_str());
    if (m_status) m_status->setString(bot.statusText().c_str());
    if (m_offsetLabel) m_offsetLabel->setString(fmt::format("{}", bot.frameOffset()).c_str());
    if (m_fileLabel) {
        if (m_files.empty()) m_fileLabel->setString("(no saved macros)");
        else m_fileLabel->setString(m_files[m_fileIndex].c_str());
        m_fileLabel->limitLabelWidth(300.f, 0.35f, 0.15f);
    }
}

void BotMenu::refreshFiles() {
    m_files = Bot::get().listMacros();
    if (m_fileIndex >= static_cast<int>(m_files.size())) m_fileIndex = 0;
    if (!m_files.empty() && PlayLayer::get() && PlayLayer::get()->m_level) {
        // pick the macro of the current level if there is one
        auto want = safeFileName(std::string(PlayLayer::get()->m_level->m_levelName));
        for (size_t i = 0; i < m_files.size(); i++) {
            if (m_files[i].rfind(want, 0) == 0) { m_fileIndex = static_cast<int>(i); break; }
        }
    }
}

void BotMenu::restartLevel() {
    auto pl = PlayLayer::get();
    if (!pl) {
        Notification::create("It will start when you play a level", NotificationIcon::Info)->show();
        return;
    }
    if (auto scene = CCDirector::get()->getRunningScene()) {
        for (auto child : CCArrayExt<CCNode*>(scene->getChildren())) {
            if (auto pause = typeinfo_cast<PauseLayer*>(child)) {
                pause->onRestartFull(nullptr);
                return;
            }
        }
    }
    pl->resetLevelFromStart();
}

void BotMenu::onRecord(CCObject*) {
    Bot::get().startRecording();
    this->restartLevel();
    this->onClose(nullptr);
}

void BotMenu::onPlay(CCObject*) {
    auto& bot = Bot::get();
    if (bot.macro.inputs.empty()) {
        Notification::create("Record or load a macro first", NotificationIcon::Warning)->show();
        return;
    }
    bot.startPlaying();
    this->restartLevel();
    this->onClose(nullptr);
}

void BotMenu::onStop(CCObject*) {
    Bot::get().stop();
    Notification::create("Bot stopped", NotificationIcon::Info)->show();
    this->refresh();
}

void BotMenu::onSave(CCObject*) {
    auto& bot = Bot::get();
    GJGameLevel* level = PlayLayer::get() ? PlayLayer::get()->m_level : nullptr;
    auto res = bot.save(level);
    if (res.isOk()) {
        Notification::create(fmt::format("Saved {}", res.unwrap()), NotificationIcon::Success)->show();
        this->refreshFiles();
    }
    else {
        Notification::create(res.unwrapErr(), NotificationIcon::Error)->show();
    }
    this->refresh();
}

void BotMenu::onLoad(CCObject*) {
    this->refreshFiles();
    if (m_files.empty()) {
        Notification::create("No macros in the folder yet", NotificationIcon::Warning)->show();
        return;
    }
    auto& bot = Bot::get();
    if (bot.state != State::Idle) bot.stop();
    auto res = bot.load(m_files[m_fileIndex]);
    if (res.isOk()) {
        Notification::create(fmt::format("Loaded {} inputs", bot.macro.inputs.size()), NotificationIcon::Success)->show();
    }
    else {
        Notification::create(res.unwrapErr(), NotificationIcon::Error)->show();
    }
    this->refresh();
}

void BotMenu::onPrevFile(CCObject*) {
    if (m_files.empty()) return;
    m_fileIndex = (m_fileIndex + static_cast<int>(m_files.size()) - 1) % static_cast<int>(m_files.size());
    this->refresh();
}

void BotMenu::onNextFile(CCObject*) {
    if (m_files.empty()) return;
    m_fileIndex = (m_fileIndex + 1) % static_cast<int>(m_files.size());
    this->refresh();
}

void BotMenu::onOpenFolder(CCObject*) {
    geode::utils::file::openFolder(Bot::get().macroDir());
}

// note: a toggler's callback runs before it flips, so the new value is !isToggled()
void BotMenu::onSafeMode(CCObject* sender) {
    Bot::get().setUserSafeMode(!static_cast<CCMenuItemToggler*>(sender)->isToggled());
}
void BotMenu::onSafeLabel(CCObject* sender) {
    Bot::get().setShowSafeLabel(!static_cast<CCMenuItemToggler*>(sender)->isToggled());
}
void BotMenu::onStatusLabel(CCObject* sender) {
    Bot::get().setShowStatusLabel(!static_cast<CCMenuItemToggler*>(sender)->isToggled());
}
void BotMenu::onDebugLog(CCObject* sender) {
    Bot::get().setDebugLog(!static_cast<CCMenuItemToggler*>(sender)->isToggled());
}

void BotMenu::onOffsetMinus(CCObject*) {
    auto& bot = Bot::get();
    bot.setFrameOffset(std::max(-5, bot.frameOffset() - 1));
    this->refresh();
}

void BotMenu::onOffsetPlus(CCObject*) {
    auto& bot = Bot::get();
    bot.setFrameOffset(std::min(5, bot.frameOffset() + 1));
    this->refresh();
}

void BotMenu::onSimTest(CCObject*) {
    auto pl = PlayLayer::get();
    if (!pl) {
        Notification::create("Open a level first", NotificationIcon::Warning)->show();
        return;
    }
    Sim::get().selfTest(pl);
    Notification::create("Sim test done (see log)", NotificationIcon::Info)->show();
}

void BotMenu::onAnalyze(CCObject*) {
    auto pl = PlayLayer::get();
    if (!pl) {
        Notification::create("Open the level first", NotificationIcon::Warning)->show();
        return;
    }
    if (Bot::get().macro.inputs.empty()) {
        Notification::create("Record, load or Auto Solve a macro first", NotificationIcon::Warning)->show();
        return;
    }
    LevelTest::get().start(pl);
    this->onClose(nullptr);
}

void BotMenu::onAnalyzeStop(CCObject*) {
    auto& test = LevelTest::get();
    if (test.running) test.cancel(PlayLayer::get(), "Analysis stopped");
    this->refresh();
}

static int const FPS_STEPS[] = { 30, 60, 120, 144, 240 };

void BotMenu::onFpsMinus(CCObject*) {
    auto& t = LevelTest::get();
    int cur = t.fps();
    int v = FPS_STEPS[0];
    for (int s : FPS_STEPS) if (s < cur) v = s;
    t.setFps(v);
    this->refresh();
}

void BotMenu::onFpsPlus(CCObject*) {
    auto& t = LevelTest::get();
    int cur = t.fps();
    int v = FPS_STEPS[4];
    for (int i = 4; i >= 0; i--) if (FPS_STEPS[i] > cur) v = FPS_STEPS[i];
    t.setFps(v);
    this->refresh();
}

void BotMenu::onThrMinus(CCObject*) {
    auto& t = LevelTest::get();
    t.setThreshold(std::max(1, t.threshold() - 1));
    this->refresh();
}

void BotMenu::onThrPlus(CCObject*) {
    auto& t = LevelTest::get();
    t.setThreshold(std::min(4, t.threshold() + 1));
    this->refresh();
}

void BotMenu::onFpPrev(CCObject*) {
    if (m_fpPage > 0) m_fpPage--;
    this->refresh();
}

void BotMenu::onFpNext(CCObject*) {
    m_fpPage++;
    this->refresh();
}

void BotMenu::onLiveCounter(CCObject* sender) {
    LevelTest::get().setLiveCounter(!static_cast<CCMenuItemToggler*>(sender)->isToggled());
}

void BotMenu::onDeathReport(CCObject* sender) {
    LevelTest::get().setDeathReport(!static_cast<CCMenuItemToggler*>(sender)->isToggled());
}

void BotMenu::onSolveStart(CCObject*) {
    auto pl = PlayLayer::get();
    if (!pl) {
        Notification::create("Open the level first", NotificationIcon::Warning)->show();
        return;
    }
    AutoSolve::get().start(pl);
    this->onClose(nullptr);
}

void BotMenu::onSolveStop(CCObject*) {
    auto& s = AutoSolve::get();
    if (s.running) s.cancel(PlayLayer::get(), "Auto Solve stopped");
    this->refresh();
}

void BotMenu::onKMinus(CCObject*) {
    auto& s = AutoSolve::get();
    s.setStepsPerDecision(std::max(1, s.stepsPerDecision() / 2));
    this->refresh();
}

void BotMenu::onKPlus(CCObject*) {
    auto& s = AutoSolve::get();
    s.setStepsPerDecision(std::min(16, s.stepsPerDecision() * 2));
    this->refresh();
}

void BotMenu::onWMinus(CCObject*) {
    auto& s = AutoSolve::get();
    s.setBeamWidth(std::max(4, s.beamWidth() / 2));
    this->refresh();
}

void BotMenu::onWPlus(CCObject*) {
    auto& s = AutoSolve::get();
    s.setBeamWidth(std::min(256, s.beamWidth() * 2));
    this->refresh();
}

void BotMenu::onShowcase(CCObject*) {
    auto& bot = Bot::get();
    if (bot.macro.inputs.empty()) {
        Notification::create("Record or load a macro first", NotificationIcon::Warning)->show();
        return;
    }
    bot.startPlaying();
    bot.showcase = true;
    this->restartLevel();
    this->onClose(nullptr);
}

void BotMenu::onProbe(CCObject*) {
    auto pl = PlayLayer::get();
    if (!pl) return;
    Sim::get().probe(pl);
    Notification::create("Probe written to probe.csv", NotificationIcon::Info)->show();
}

void BotMenu::onClose(CCObject*) {
    if (s_current == this) s_current = nullptr;
    this->setKeypadEnabled(false);
    this->setTouchEnabled(false);
    this->removeFromParentAndCleanup(true);
}

void BotMenu::keyBackClicked() {
    this->onClose(nullptr);
}

void BotMenu::onExit() {
    if (s_current == this) s_current = nullptr;
    FLAlertLayer::onExit();
}

} // namespace bgb
