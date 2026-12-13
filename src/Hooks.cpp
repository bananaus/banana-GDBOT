#include "Bot.hpp"
#include "Menu.hpp"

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
        if (!isPlayLayer(this)) {
            GJBaseGameLayer::handleButton(down, button, isPlayer1);
            return;
        }
        // while a macro plays, only the bot can click
        if (bot.state == State::Playing && !bot.injecting) return;

        size_t qBefore = m_queuedButtons.size();
        GJBaseGameLayer::handleButton(down, button, isPlayer1);
        if (bot.debugLog()) {
            log::info("[hb] down {} btn {} p1 {} inProcess {} injecting {} queue {}->{} prog {} x {:.3f}", down, button, isPlayer1,
                bot.inProcess, bot.injecting, qBefore, m_queuedButtons.size(), m_gameState.m_currentProgress,
                m_player1 ? m_player1->getPositionX() : 0.f);
        }

        if (bot.state == State::Recording && !bot.injecting) {
            uint32_t frame = bot.inProcess ? bot.stepFrame : m_gameState.m_currentProgress;
            bot.record(frame, button, !isPlayer1, down);
        }
    }

    void processCommands(float dt, bool isHalfTick, bool isLastTick) {
        if (!isPlayLayer(this)) {
            GJBaseGameLayer::processCommands(dt, isHalfTick, isLastTick);
            return;
        }
        auto& bot = Bot::get();
        bot.stepFrame = m_gameState.m_currentProgress;
        if (bot.state == State::Playing) bot.inject(this, bot.stepFrame);
        bot.inProcess = true;
        GJBaseGameLayer::processCommands(dt, isHalfTick, isLastTick);
        bot.inProcess = false;
        if (bot.debugLog() && (bot.stepFrame % 240 == 0) && m_player1) {
            log::info("[pos] prog {} -> {} x {:.4f} y {:.4f} half {} last {}", bot.stepFrame, m_gameState.m_currentProgress,
                m_player1->getPositionX(), m_player1->getPositionY(), isHalfTick, isLastTick);
        }
    }

    void processQueuedButtons(float dt, bool clearInputQueue) {
        auto& bot = Bot::get();
        if (!isPlayLayer(this) || !bot.debugLog() || m_queuedButtons.empty()) {
            GJBaseGameLayer::processQueuedButtons(dt, clearInputQueue);
            return;
        }
        for (auto const& c : m_queuedButtons) {
            log::info("[q] before: btn {} push {} p2 {} step {} ts {:.6f} | prog {} stepFrame {} inProcess {} clear {}",
                static_cast<int>(c.m_button), c.m_isPush, c.m_isPlayer2, c.m_step, c.m_timestamp,
                m_gameState.m_currentProgress, bot.stepFrame, bot.inProcess, clearInputQueue);
        }
        GJBaseGameLayer::processQueuedButtons(dt, clearInputQueue);
        log::info("[q] after: {} left, x {:.3f}", m_queuedButtons.size(), m_player1 ? m_player1->getPositionX() : 0.f);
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
        f->safeLabel->setAnchorPoint({ 0.f, 0.f });
        f->safeLabel->setPosition({ 6.f, 6.f });
        f->safeLabel->setOpacity(160);
        f->safeLabel->setColor({ 120, 255, 140 });
        f->safeLabel->setID("bgb-safe-label"_spr);
        this->addChild(f->safeLabel, 1000);

        f->statusLabel = CCLabelBMFont::create("", "bigFont.fnt");
        f->statusLabel->setScale(0.35f);
        f->statusLabel->setAnchorPoint({ 0.f, 0.f });
        f->statusLabel->setPosition({ 6.f, 20.f });
        f->statusLabel->setOpacity(190);
        f->statusLabel->setColor({ 255, 214, 10 });
        f->statusLabel->setID("bgb-status-label"_spr);
        this->addChild(f->statusLabel, 1000);
        (void)win;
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
        // the new attempt was just counted; undo it in Safe Mode
        if (bot.safeActive()) this->bgbRestoreBase();
        else this->bgbSetBase();
    }

    void levelComplete() {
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
        if (Bot::get().safeActive()) {
            bool old = m_isTestMode;
            m_isTestMode = true; // no new best in test mode
            PlayLayer::destroyPlayer(player, object);
            m_isTestMode = old;
            return;
        }
        PlayLayer::destroyPlayer(player, object);
    }

    void onQuit() {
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
        if (f->safeLabel) f->safeLabel->setVisible(bot.safeActive() && bot.showSafeLabel());
        if (f->statusLabel) {
            bool show = bot.state != State::Idle && bot.showStatusLabel();
            f->statusLabel->setVisible(show);
            if (show) f->statusLabel->setString(bot.statusText().c_str());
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
