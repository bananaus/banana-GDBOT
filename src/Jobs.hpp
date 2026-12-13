#pragma once

#include <unordered_set>

#include "Bot.hpp"
#include <Geode/Geode.hpp>
#include <Geode/Bindings.hpp>
#include <map>

namespace bgb {

// one click (or several inputs on the same step) of a macro
struct FPEvent {
    size_t first = 0;      // index of the first input in the macro
    size_t count = 1;      // inputs that share this step
    uint32_t frame = 0;
    float x = 0.f;
    float percent = 0.f;
    int early = 0;         // steps it can be pressed earlier and still survive
    int late = 0;          // steps it can be pressed later
    bool cappedEarly = false;
    bool cappedLate = false;
    bool tested = false;
};

class LevelTest {
public:
    static LevelTest& get();

    // settings (saved)
    int fps() const;
    void setFps(int v);
    int threshold() const;          // frames at fps
    void setThreshold(int v);
    bool liveCounter() const;
    void setLiveCounter(bool v);
    bool deathReport() const;
    void setDeathReport(bool v);

    int maxShift() const { return 16; } // steps tested on each side

    // results
    std::string levelKey;            // which level the results are for
    std::vector<FPEvent> events;
    std::vector<size_t> fpList;      // indices into events
    bool isFP(FPEvent const& e) const;
    float windowFrames(FPEvent const& e) const;
    void rebuildList();
    std::string resultText() const;
    std::vector<std::pair<size_t, int>> mostDied(std::string const& key) const;

    // analysis job
    bool running = false;
    std::string status = "Not analyzed yet";
    void start(PlayLayer* pl);
    void cancel(PlayLayer* pl, std::string const& why);
    bool tick(PlayLayer* pl);        // true = the job used this frame

    // live play
    std::vector<std::pair<uint32_t, bool>> attemptInputs; // user clicks this attempt
    void onUserInput(uint32_t frame, bool down);
    void onAttemptStart();
    void onDeath(PlayLayer* pl);
    int passedCount(PlayLayer* pl) const;

    static std::string keyFor(GJGameLevel* level);
    void saveResults();
    void loadResults(std::string const& key);

private:
    // job state
    enum class Stage { Main, Early, Late };
    Stage m_stage = Stage::Main;
    size_t m_event = 0;
    size_t m_inputIdx = 0;
    int m_shift = 0;
    cocos2d::CCObject* m_eventCp = nullptr;
    bool m_stateIsMain = true;
    bool m_holding[2] = { false, false };

    void applyInputsAt(PlayLayer* pl, uint32_t frame, size_t& idx, int skipEvent, int shiftEvent, int shift);
    bool runShift(PlayLayer* pl, int shift);
    void finish(PlayLayer* pl, std::string const& msg);
};

class AutoSolve {
public:
    static AutoSolve& get();

    int stepsPerDecision() const;
    void setStepsPerDecision(int v);
    int beamWidth() const;
    void setBeamWidth(int v);

    bool running = false;
    bool solved = false;
    std::string status = "Ready";
    float bestPercent = 0.f;
    uint64_t tries = 0;

    void start(PlayLayer* pl);
    void cancel(PlayLayer* pl, std::string const& why);
    bool tick(PlayLayer* pl);

private:
    // beam search: many paths move forward together, one decision (K steps) at a time
    struct Node { int parent; uint8_t act; };
    struct State { cocos2d::CCObject* cp; int node; bool held; };
    std::vector<Node> m_nodes;
    std::vector<State> m_beam;
    std::vector<State> m_next;          // children of the current decision (built across frames)
    std::unordered_set<uint64_t> m_seen;
    size_t m_idx = 0;                   // next beam state to expand
    size_t m_decision = 0;
    uint32_t m_startFrame = 0;
    int m_k = 2;
    int m_width = 48;
    int m_retries = 0;
    cocos2d::CCObject* m_rootCp = nullptr;

    void clearBeam();
    void clearAll();
    void buildMacro(int node);
    void finish(PlayLayer* pl, std::string const& msg, bool ok);
    void restartSearch(PlayLayer* pl);
};

} // namespace bgb
