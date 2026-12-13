#pragma once

#include <Geode/Geode.hpp>
#include <Geode/Bindings.hpp>

namespace bgb {

// Runs game physics ahead of time (without drawing) and rewinds with checkpoints.
// This is the base for the frame perfect analysis and Auto Solve.
class Sim {
public:
    static Sim& get();

    bool active = false;     // true while the simulator drives the game
    bool died = false;       // set by the destroyPlayer hook while active
    bool completed = false;  // set by the levelComplete hook while active

    cocos2d::CCObject* save(PlayLayer* pl);
    void load(PlayLayer* pl, cocos2d::CCObject* cp);
    static void drop(cocos2d::CCObject*& cp);

    // advances exactly one physics step (progress +2); false if the player died
    bool step(PlayLayer* pl);
    void press(PlayLayer* pl, int button, bool player2, bool down);
    static bool holding(PlayLayer* pl);
    void syncHold(PlayLayer* pl, bool held);
    static uint32_t frame(PlayLayer* pl) { return pl->m_gameState.m_currentProgress; }
    static bool pastEnd(PlayLayer* pl);

    // ground truth check for the self test
    bool truthPending = false;
    uint32_t truthFrame = 0;
    void selfTest(PlayLayer* pl);
    // records jump arcs of every gamemode in the level (for level design), writes probe.csv
    void probe(PlayLayer* pl);
    void onRealStep(PlayLayer* pl);
};

} // namespace bgb
