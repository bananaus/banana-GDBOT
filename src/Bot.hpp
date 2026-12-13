#pragma once

#include <Geode/Geode.hpp>
#include <Geode/Bindings.hpp>
#include <string>
#include <vector>

namespace bgb {

struct Input {
    uint32_t frame = 0;
    uint8_t button = 1;   // 1 = jump, 2 = left, 3 = right
    bool player2 = false;
    bool down = true;
};

struct Macro {
    std::string levelName;
    int levelID = 0;
    // frames are GJGameState::m_currentProgress values (480 per second in 2.2091)
    double framerate = 480.0;
    std::vector<Input> inputs;
};

enum class State { Idle, Recording, Playing };

// Level Test or Auto Solve is driving the game
bool jobsRunning();

class Bot {
public:
    static Bot& get();

    State state = State::Idle;
    Macro macro;
    size_t playIndex = 0;

    // set while the bot itself calls handleButton
    bool injecting = false;
    // set while GJBaseGameLayer::processCommands is running
    bool inProcess = false;
    // m_currentProgress at the start of the current processCommands call
    uint32_t stepFrame = 0;
    // the bot played at some point in the current attempt
    bool botUsedThisAttempt = false;
    int dtLogLeft = 0;
    // Showcase: play with the bot's labels hidden
    bool showcase = false;

    // settings (saved)
    bool userSafeMode() const;
    void setUserSafeMode(bool v);
    bool showSafeLabel() const;
    void setShowSafeLabel(bool v);
    bool showStatusLabel() const;
    void setShowStatusLabel(bool v);
    int frameOffset() const;
    void setFrameOffset(int v);
    bool debugLog() const;
    void setDebugLog(bool v);

    // Safe Mode is forced while the bot plays
    bool safeActive() const {
        return this->userSafeMode() || state == State::Playing || botUsedThisAttempt || jobsRunning();
    }

    // Click Between Frames makes real clicks land between physics steps, which a
    // step based macro can't reproduce. While recording we switch it to "Click on Steps".
    bool cbfChanged = false;
    void setCbfStepMode(bool on);

    void startRecording();
    void startPlaying();
    void stop();

    // called after PlayLayer::resetLevel
    void onReset(GJBaseGameLayer* layer, bool practice);
    void record(uint32_t frame, int button, bool player2, bool down);
    void inject(GJBaseGameLayer* layer, uint32_t frame);

    // files
    asp::fs::Path macroDir() const;
    std::vector<std::string> listMacros() const;
    geode::Result<std::string> save(GJGameLevel* level);
    geode::Result<> load(std::string const& fileName);

    std::string statusText() const;
};

std::string safeFileName(std::string const& name);

} // namespace bgb
