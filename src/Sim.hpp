#pragma once

#include <Geode/Geode.hpp>
#include <Geode/Bindings.hpp>

namespace bgb {

// Runs game physics ahead of time (without drawing) and rewinds with checkpoints.
// This is the base for the frame perfect analysis and Auto Solve.
class Sim {
public:
    static Sim& get();

    bool active = false;   // true while the simulator drives the game
    bool died = false;     // set by the destroyPlayer hook while active

    // ground truth check for the self test
    bool truthPending = false;
    uint32_t truthFrame = 0;

    // Self test: compares simulated physics with the real game.
    void selfTest(PlayLayer* pl);
    void onRealStep(PlayLayer* pl);
};

} // namespace bgb
