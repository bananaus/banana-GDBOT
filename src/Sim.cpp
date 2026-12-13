#include "Sim.hpp"

#include <chrono>

using namespace geode::prelude;

namespace bgb {

Sim& Sim::get() {
    static Sim sim;
    return sim;
}

static std::string posStr(PlayLayer* pl) {
    auto p = pl->m_player1;
    if (!p) return "none";
    return fmt::format("prog {} pos ({:.4f}, {:.4f}) mpos ({:.4f}, {:.4f}) vy {:.5f} ground {} dead {}",
        pl->m_gameState.m_currentProgress, p->getPositionX(), p->getPositionY(),
        p->m_position.x, p->m_position.y, p->m_yVelocity, p->m_isOnGround, p->m_isDead);
}

void Sim::selfTest(PlayLayer* pl) {
    if (!pl || !pl->m_player1) return;
    using clock = std::chrono::steady_clock;

    auto cp = pl->createCheckpoint();
    if (!cp) {
        log::warn("[sim] createCheckpoint returned null");
        return;
    }
    cp->retain();
    uint32_t p0 = pl->m_gameState.m_currentProgress;
    log::info("[sim] start   {}", posStr(pl));

    // A: processCommands only
    active = true;
    died = false;
    auto t0 = clock::now();
    for (int i = 0; i < 240; i++) pl->processCommands(1.f / 240.f, false, false);
    auto t1 = clock::now();
    log::info("[sim] A(pc)   {} died {} time {}us", posStr(pl), died,
        std::chrono::duration_cast<std::chrono::microseconds>(t1 - t0).count());

    pl->loadFromCheckpoint(cp);
    log::info("[sim] restore {}", posStr(pl));

    // B: full update (one step + postUpdate per call)
    died = false;
    t0 = clock::now();
    for (int i = 0; i < 240; i++) pl->update(1.f / 240.f);
    t1 = clock::now();
    log::info("[sim] B(upd)  {} died {} time {}us", posStr(pl), died,
        std::chrono::duration_cast<std::chrono::microseconds>(t1 - t0).count());

    pl->loadFromCheckpoint(cp);
    active = false;
    log::info("[sim] restore {}", posStr(pl));
    cp->release();

    truthFrame = p0 + 480;
    truthPending = true;
}

void Sim::onRealStep(PlayLayer* pl) {
    if (!truthPending) return;
    if (pl->m_gameState.m_currentProgress >= truthFrame) {
        truthPending = false;
        log::info("[sim] REAL    {}", posStr(pl));
    }
}

} // namespace bgb
