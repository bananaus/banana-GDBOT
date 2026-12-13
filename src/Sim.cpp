#include "Sim.hpp"
#include "Bot.hpp"

#include <chrono>

using namespace geode::prelude;

namespace bgb {

Sim& Sim::get() {
    static Sim sim;
    return sim;
}

namespace {
// player values the game's checkpoints do not keep (jump timers, held buttons)
struct PlayerExtra {
    geode::SeedValueRSV jumpRelatedAC2;
    double lastJumpTime = 0, lastLandTime = 0, lastFlipTime = 0, lastSpiderFlipTime = 0, totalTime = 0;
    bool fixRobotJump = false, hasEverJumped = false, wasTouchingGround = false, isRising = false, touchingGround = false;
    bool wasRobotJump = false, wasJumpBuffered = false, jumpBuffered = false, statePreJump = false, ringJumpedSincePress = false;
    std::map<int, bool> holding;

    void read(PlayerObject* p) {
        jumpRelatedAC2 = p->m_jumpRelatedAC2;
        lastJumpTime = p->m_lastJumpTime; lastLandTime = p->m_lastLandTime; lastFlipTime = p->m_lastFlipTime;
        lastSpiderFlipTime = p->m_lastSpiderFlipTime; totalTime = p->m_totalTime;
        fixRobotJump = p->m_fixRobotJump; hasEverJumped = p->m_hasEverJumped; wasTouchingGround = p->m_wasTouchingGround;
        isRising = p->m_isRising; touchingGround = p->m_touchingGround; wasRobotJump = p->m_wasRobotJump;
        wasJumpBuffered = p->m_wasJumpBuffered; jumpBuffered = p->m_jumpBuffered; statePreJump = p->m_statePreJump;
        ringJumpedSincePress = p->m_ringJumpedSincePress;
        holding = p->m_holdingButtons;
    }
    void write(PlayerObject* p) const {
        p->m_jumpRelatedAC2 = jumpRelatedAC2;
        p->m_lastJumpTime = lastJumpTime; p->m_lastLandTime = lastLandTime; p->m_lastFlipTime = lastFlipTime;
        p->m_lastSpiderFlipTime = lastSpiderFlipTime; p->m_totalTime = totalTime;
        p->m_fixRobotJump = fixRobotJump; p->m_hasEverJumped = hasEverJumped; p->m_wasTouchingGround = wasTouchingGround;
        p->m_isRising = isRising; p->m_touchingGround = touchingGround; p->m_wasRobotJump = wasRobotJump;
        p->m_wasJumpBuffered = wasJumpBuffered; p->m_jumpBuffered = jumpBuffered; p->m_statePreJump = statePreJump;
        p->m_ringJumpedSincePress = ringJumpedSincePress;
        p->m_holdingButtons = holding;
    }
};

class SimSave : public CCObject {
public:
    CheckpointObject* cp = nullptr;
    PlayerExtra p1, p2;
    bool hasP2 = false;
    ~SimSave() override { if (cp) cp->release(); }
};
}

CCObject* Sim::save(PlayLayer* pl) {
    auto cp = pl->createCheckpoint();
    if (!cp) return nullptr;
    auto s = new SimSave();
    s->autorelease();
    s->retain();
    cp->retain();
    s->cp = cp;
    if (pl->m_player1) s->p1.read(pl->m_player1);
    if (pl->m_player2) { s->p2.read(pl->m_player2); s->hasP2 = true; }
    return s;
}

void Sim::load(PlayLayer* pl, CCObject* obj) {
    if (!obj) return;
    auto s = static_cast<SimSave*>(obj);
    auto c = s->cp;
    pl->m_queuedButtons.clear();
    pl->loadFromCheckpoint(c);
    // loadFromCheckpoint moves the sprites but not the physics position
    if (pl->m_player1 && c->m_player1Checkpoint) pl->m_player1->m_position = c->m_player1Checkpoint->m_position;
    if (pl->m_player2 && c->m_player2Checkpoint) pl->m_player2->m_position = c->m_player2Checkpoint->m_position;
    if (pl->m_player1) s->p1.write(pl->m_player1);
    if (pl->m_player2 && s->hasP2) s->p2.write(pl->m_player2);
    died = false;
    completed = false;
}

void Sim::drop(CCObject*& cp) {
    if (cp) cp->release();
    cp = nullptr;
}

bool Sim::pastEnd(PlayLayer* pl) {
    return pl->m_player1 && pl->m_levelLength > 0.f && pl->m_player1->getPositionX() >= pl->m_levelLength;
}

bool Sim::step(PlayLayer* pl) {
    uint32_t start = frame(pl);
    // update() runs the physics steps that fit in dt; normally exactly one
    for (int guard = 0; guard < 4 && frame(pl) == start; guard++) {
        pl->update(1.f / 240.f);
        if (died) break;
    }
    return !died;
}

void Sim::press(PlayLayer* pl, int button, bool player2, bool down) {
    pl->handleButton(down, button, !player2);
}

bool Sim::holding(PlayLayer* pl) {
    if (!pl->m_player1) return false;
    auto& m = pl->m_player1->m_holdingButtons;
    auto it = m.find(1);
    return it != m.end() && it->second;
}

void Sim::syncHold(PlayLayer* pl, bool held) {
    if (holding(pl) != held) this->press(pl, 1, false, held);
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

    auto cp = this->save(pl);
    if (!cp) {
        log::warn("[sim] createCheckpoint returned null");
        return;
    }
    uint32_t p0 = frame(pl);
    log::info("[sim] start   {}", posStr(pl));

    active = true;
    died = false;
    auto t0 = clock::now();
    for (int i = 0; i < 240; i++) pl->processCommands(1.f / 240.f, false, false);
    auto t1 = clock::now();
    log::info("[sim] A(pc)   {} died {} time {}us", posStr(pl), died,
        std::chrono::duration_cast<std::chrono::microseconds>(t1 - t0).count());

    this->load(pl, cp);
    log::info("[sim] restore {}", posStr(pl));

    for (int run = 1; run <= 2; run++) {
        t0 = clock::now();
        for (int i = 0; i < 240; i++) this->step(pl);
        t1 = clock::now();
        log::info("[sim] B{}     {} died {} time {}us", run, posStr(pl), died,
            std::chrono::duration_cast<std::chrono::microseconds>(t1 - t0).count());
        this->load(pl, cp);
        log::info("[sim] restore {}", posStr(pl));
    }
    active = false;
    log::info("[sim] restore {}", posStr(pl));
    drop(cp);

    truthFrame = p0 + 480;
    truthPending = true;
}

static char const* modeName(PlayerObject* p) {
    if (p->m_isShip) return "ship";
    if (p->m_isBall) return "ball";
    if (p->m_isBird) return "ufo";
    if (p->m_isDart) return "wave";
    if (p->m_isRobot) return "robot";
    if (p->m_isSpider) return "spider";
    if (p->m_isSwing) return "swing";
    return "cube";
}

void Sim::probe(PlayLayer* pl) {
    if (!pl || !pl->m_player1) return;
    auto start = this->save(pl);
    if (!start) return;
    active = true;
    std::string out = "mode,hold,step,x,y,vy,ground,upside\n";
    std::string last;
    int settle = 0;
    int const holds[] = { 1, 2, 3, 4, 6, 8, 12, 16, 20, 24, 32, 40, 48, 64, 80, 9999 };
    for (int s = 0; s < 240 * 120; s++) {
        auto p = pl->m_player1;
        std::string m = modeName(p);
        if (m != last) { last = m; settle = 60; }
        if (settle > 1) settle--;
        else if (settle == 1 && p->m_isOnGround) {
            settle = 0;
            log::info("[probe] probing {} at x {:.1f}", m, p->m_position.x);
            auto cp = this->save(pl);
            for (int h : holds) {
                this->load(pl, cp);
                float x0 = pl->m_player1->m_position.x;
                this->press(pl, 1, false, true);
                for (int i = 0; i < 400; i++) {
                    if (i == h) this->press(pl, 1, false, false);
                    this->step(pl);
                    auto q = pl->m_player1;
                    out += fmt::format("{},{},{},{:.4f},{:.4f},{:.5f},{},{}\n", m, h, i + 1, q->m_position.x - x0,
                        q->m_position.y, q->m_yVelocity, q->m_isOnGround, q->m_isUpsideDown);
                }
                if (Sim::holding(pl)) this->press(pl, 1, false, false);
            }
            this->load(pl, cp);
            drop(cp);
        }
        this->step(pl);
        if (pastEnd(pl)) break;
    }
    log::info("[probe] main line ended at x {:.1f}", pl->m_player1->m_position.x);
    this->load(pl, start);
    drop(start);
    active = false;
    auto path = Bot::get().macroDir() / "probe.csv";
    (void)geode::utils::file::writeString(path, out);
    log::info("[probe] wrote {} bytes", out.size());
}

void Sim::onRealStep(PlayLayer* pl) {
    if (!truthPending) return;
    if (frame(pl) >= truthFrame) {
        truthPending = false;
        log::info("[sim] REAL    {} (target {})", posStr(pl), truthFrame);
    }
}

} // namespace bgb
