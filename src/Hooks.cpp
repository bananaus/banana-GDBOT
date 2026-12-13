#include "Bot.hpp"
#include "Menu.hpp"
#include "Sim.hpp"
#include "Jobs.hpp"

#include <Geode/modify/GJBaseGameLayer.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/modify/GameStatsManager.hpp>

using namespace geode::prelude;
using bgb::Bot;
using bgb::State;

static bool isPlayLayer(GJBaseGameLayer* layer) {
    auto pl = PlayLayer::get();
    return pl && static_cast<GJBaseGameLayer*>(pl) == layer;
}

class $modify(BGBBaseLayer, GJBaseGameLayer) {
    void handleButton(bool down, int button, bool isPlayer1) {
        auto& bot = Bot::get();
        if (!isPlayLayer(this) || bgb::Sim::get().active) {
            GJBaseGameLayer::handleButton(down, button, isPlayer1);
            return;
        }
        // while a macro plays, only the bot can click
        if (bot.state == State::Playing && !bot.injecting) return;

        GJBaseGameLayer::handleButton(down, button, isPlayer1);

        if (bot.state != State::Playing && !bot.injecting && button == 1 && isPlayer1) {
            uint32_t f = bot.inProcess ? bot.stepFrame : m_gameState.m_currentProgress;
            bgb::LevelTest::get().onUserInput(f, down);
        }

        if (bot.state == State::Recording && !bot.injecting) {
            uint32_t frame = bot.inProcess ? bot.stepFrame : m_gameState.m_currentProgress;
            bot.record(frame, button, !isPlayer1, down);
        }
    }

    void update(float dt) {
        auto& sim = bgb::Sim::get();
        if (!sim.active && isPlayLayer(this)) {
            auto pl = static_cast<PlayLayer*>(static_cast<GJBaseGameLayer*>(this));
            auto& lt = bgb::LevelTest::get();
            auto& as = bgb::AutoSolve::get();
            if (lt.running || as.running) {
                sim.active = true;
                if (lt.running) lt.tick(pl);
                else as.tick(pl);
                sim.active = false;
                return;
            }
        }
        GJBaseGameLayer::update(dt);
    }

    void processCommands(float dt, bool isHalfTick, bool isLastTick) {
        if (!isPlayLayer(this) || bgb::Sim::get().active) {
            GJBaseGameLayer::processCommands(dt, isHalfTick, isLastTick);
            return;
        }
        auto& bot = Bot::get();
        if (bot.dtLogLeft > 0 && bot.debugLog()) {
            bot.dtLogLeft--;
            log::info("[dt] prog {} dt {:.7f} half {} last {}", m_gameState.m_currentProgress, dt, isHalfTick, isLastTick);
        }
        bot.stepFrame = m_gameState.m_currentProgress;
        if (bot.state == State::Playing) bot.inject(this, bot.stepFrame);
        bot.inProcess = true;
        GJBaseGameLayer::processCommands(dt, isHalfTick, isLastTick);
        bot.inProcess = false;
        bgb::Sim::get().onRealStep(static_cast<PlayLayer*>(static_cast<GJBaseGameLayer*>(this)));
        if (bot.debugLog() && (bot.stepFrame % 480 == 0) && m_player1) {
            log::info("[pos] prog {} -> {} x {:.4f} y {:.4f} half {} last {}", bot.stepFrame, m_gameState.m_currentProgress,
                m_player1->getPositionX(), m_player1->getPositionY(), isHalfTick, isLastTick);
        }
    }

};

class $modify(BGBPlayLayer, PlayLayer) {
    struct Fields {
        bool forcedTestMode = false;
        bool realTestMode = false;
        bool hasBase = false;
        int baseAttempts = 0;
        int baseJumps = 0;
        int baseClicks = 0;
        CCLabelBMFont* safeLabel = nullptr;
        CCLabelBMFont* statusLabel = nullptr;
        CCLabelBMFont* fpLabel = nullptr;
        bool deathReported = false;
    };

    void bgbSetBase() {
        if (!m_level) return;
        auto f = m_fields.self();
        f->baseAttempts = m_level->m_attempts.value();
        f->baseJumps = m_level->m_jumps.value();
        f->baseClicks = m_level->m_clicks.value();
        f->hasBase = true;
    }

    void bgbRestoreBase() {
        auto f = m_fields.self();
        if (!m_level || !f->hasBase) return;
        m_level->m_attempts = f->baseAttempts;
        m_level->m_jumps = f->baseJumps;
        m_level->m_clicks = f->baseClicks;
    }

    void bgbUndoForcedTestMode() {
        auto f = m_fields.self();
        if (f->forcedTestMode) {
            m_isTestMode = f->realTestMode;
            f->forcedTestMode = false;
        }
    }

    bool init(GJGameLevel* level, bool dontCreateObjects) {
        if (level) {
            // remember the real stats before the first attempt is counted
            auto f = m_fields.self();
            f->baseAttempts = level->m_attempts.value();
            f->baseJumps = level->m_jumps.value();
            f->baseClicks = level->m_clicks.value();
            f->hasBase = true;
        }
        if (!PlayLayer::init(level, dontCreateObjects)) return false;
        auto f = m_fields.self();
        f->realTestMode = m_isTestMode;

        auto win = CCDirector::get()->getWinSize();
        f->safeLabel = CCLabelBMFont::create("SAFE MODE", "bigFont.fnt");
        f->safeLabel->setScale(0.35f);
        f->safeLabel->setAnchorPoint({ 1.f, 1.f });
        f->safeLabel->setPosition({ win.width - 6.f, win.height - 26.f });
        f->safeLabel->setOpacity(160);
        f->safeLabel->setColor({ 120, 255, 140 });
        f->safeLabel->setID("bgb-safe-label"_spr);
        this->addChild(f->safeLabel, 1000);

        f->statusLabel = CCLabelBMFont::create("", "bigFont.fnt");
        f->statusLabel->setScale(0.35f);
        f->statusLabel->setAnchorPoint({ 1.f, 1.f });
        f->statusLabel->setPosition({ win.width - 6.f, win.height - 40.f });
        f->statusLabel->setOpacity(190);
        f->statusLabel->setColor({ 255, 214, 10 });
        f->statusLabel->setID("bgb-status-label"_spr);
        this->addChild(f->statusLabel, 1000);

        f->fpLabel = CCLabelBMFont::create("", "bigFont.fnt");
        f->fpLabel->setScale(0.35f);
        f->fpLabel->setAnchorPoint({ 1.f, 1.f });
        f->fpLabel->setPosition({ win.width - 6.f, win.height - 54.f });
        f->fpLabel->setOpacity(190);
        f->fpLabel->setColor({ 120, 200, 255 });
        f->fpLabel->setID("bgb-fp-label"_spr);
        this->addChild(f->fpLabel, 1000);

        bgb::LevelTest::get().loadResults(bgb::LevelTest::keyFor(m_level));
        return true;
    }

    void resetLevel() {
        auto& bot = Bot::get();
        this->bgbUndoForcedTestMode();
        // end of the previous attempt
        if (bot.safeActive()) this->bgbRestoreBase();
        else this->bgbSetBase();

        PlayLayer::resetLevel();

        bot.onReset(this, m_isPracticeMode);
        bgb::LevelTest::get().onAttemptStart();
        m_fields->deathReported = false;
        // the new attempt was just counted; undo it in Safe Mode
        if (bot.safeActive()) this->bgbRestoreBase();
        else this->bgbSetBase();
    }

    void levelComplete() {
        if (bgb::Sim::get().active) {
            bgb::Sim::get().completed = true;
            return;
        }
        if (Bot::get().safeActive()) {
            auto f = m_fields.self();
            if (!f->forcedTestMode) {
                f->realTestMode = m_isTestMode;
                f->forcedTestMode = true;
            }
            m_isTestMode = true; // the game does not save completions in test mode
            PlayLayer::levelComplete();
            this->bgbRestoreBase();
            return;
        }
        PlayLayer::levelComplete();
    }

    void destroyPlayer(PlayerObject* player, GameObject* object) {
        auto& sim = bgb::Sim::get();
        if (sim.active) {
            if (object != m_anticheatSpike) sim.died = true;
            return;
        }
        if (Bot::get().safeActive()) {
            bool old = m_isTestMode;
            m_isTestMode = true; // no new best in test mode
            PlayLayer::destroyPlayer(player, object);
            m_isTestMode = old;
        }
        else {
            PlayLayer::destroyPlayer(player, object);
        }
        if (object != m_anticheatSpike && player && player->m_isDead && !m_fields->deathReported
            && Bot::get().state != State::Playing) {
            m_fields->deathReported = true;
            bgb::LevelTest::get().onDeath(this);
        }
    }

    void onQuit() {
        auto& lt = bgb::LevelTest::get();
        auto& as = bgb::AutoSolve::get();
        if (lt.running) lt.cancel(nullptr, "Analysis stopped");
        if (as.running) as.cancel(nullptr, "Auto Solve stopped");
        auto& bot = Bot::get();
        if (bot.safeActive()) this->bgbRestoreBase();
        this->bgbUndoForcedTestMode();
        if (bot.state != State::Idle) bot.stop();
        bot.botUsedThisAttempt = false;
        PlayLayer::onQuit();
    }

    void postUpdate(float dt) {
        PlayLayer::postUpdate(dt);
        auto& bot = Bot::get();
        auto f = m_fields.self();
        auto& lt = bgb::LevelTest::get();
        auto& as = bgb::AutoSolve::get();
        if (f->safeLabel) f->safeLabel->setVisible(bot.safeActive() && bot.showSafeLabel());
        if (f->statusLabel) {
            std::string text;
            if (lt.running) text = lt.status;
            else if (as.running) text = as.status;
            else if (bot.state != State::Idle && bot.showStatusLabel() && !bot.showcase) text = bot.statusText();
            f->statusLabel->setVisible(!text.empty());
            if (!text.empty()) f->statusLabel->setString(text.c_str());
        }
        if (f->fpLabel) {
            bool show = lt.liveCounter() && !lt.running && !as.running && !bot.showcase && !lt.fpList.empty()
                && bgb::LevelTest::keyFor(m_level) == lt.levelKey;
            f->fpLabel->setVisible(show);
            if (show) f->fpLabel->setString(fmt::format("FP {} of {}", lt.passedCount(this), lt.fpList.size()).c_str());
        }
    }
};

class $modify(BGBStats, GameStatsManager) {
    void incrementStat(char const* key, int amount) {
        // jumps ("1") and attempts ("2") do not count in Safe Mode
        if (key && PlayLayer::get() && Bot::get().safeActive()) {
            std::string_view k(key);
            if (k == "1" || k == "2") return;
        }
        GameStatsManager::incrementStat(key, amount);
    }
};

$on_mod(Loaded) {
    listenForKeybindSettingPresses("open-menu", [](Keybind const&, bool down, bool repeat, double) {
        if (down && !repeat) bgb::BotMenu::toggle();
    });
}
