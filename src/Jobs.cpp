#include "Jobs.hpp"
#include "Sim.hpp"

#include <algorithm>
#include <chrono>
#include <climits>
#include <cstdint>
#include <cstdlib>

using namespace geode::prelude;

namespace bgb {

bool jobsRunning() {
    return LevelTest::get().running || AutoSolve::get().running;
}

using Clock = std::chrono::steady_clock;
static constexpr auto TICK_BUDGET = std::chrono::milliseconds(12);

static float playerX(PlayLayer* pl) {
    return pl->m_player1 ? pl->m_player1->getPositionX() : 0.f;
}

static float percentAt(PlayLayer* pl, float x) {
    if (pl->m_levelLength <= 0.f) return 0.f;
    return std::clamp(x / pl->m_levelLength * 100.f, 0.f, 100.f);
}

// =====================================================================
// Level Test
// =====================================================================

LevelTest& LevelTest::get() {
    static LevelTest lt;
    return lt;
}

int LevelTest::fps() const { return static_cast<int>(Mod::get()->getSavedValue<int64_t>("fp-fps", 60)); }
void LevelTest::setFps(int v) { Mod::get()->setSavedValue<int64_t>("fp-fps", v); this->rebuildList(); }
int LevelTest::threshold() const { return static_cast<int>(Mod::get()->getSavedValue<int64_t>("fp-threshold", 1)); }
void LevelTest::setThreshold(int v) { Mod::get()->setSavedValue<int64_t>("fp-threshold", v); this->rebuildList(); }
bool LevelTest::liveCounter() const { return Mod::get()->getSavedValue<bool>("fp-live", true); }
void LevelTest::setLiveCounter(bool v) { Mod::get()->setSavedValue<bool>("fp-live", v); }
bool LevelTest::deathReport() const { return Mod::get()->getSavedValue<bool>("fp-death-report", true); }
void LevelTest::setDeathReport(bool v) { Mod::get()->setSavedValue<bool>("fp-death-report", v); }

float LevelTest::windowFrames(FPEvent const& e) const {
    // window in steps (240 per second) converted to frames at the chosen fps
    return static_cast<float>(e.early + e.late + 1) * static_cast<float>(this->fps()) / 240.f;
}

bool LevelTest::isFP(FPEvent const& e) const {
    if (!e.tested) return false;
    return this->windowFrames(e) <= static_cast<float>(this->threshold()) + 0.001f;
}

void LevelTest::rebuildList() {
    fpList.clear();
    for (size_t i = 0; i < events.size(); i++) {
        if (this->isFP(events[i])) fpList.push_back(i);
    }
}

std::string LevelTest::resultText() const {
    if (running) return status;
    if (events.empty()) return status;
    return fmt::format("{} frame perfects in {} clicks", fpList.size(), events.size());
}

std::string LevelTest::keyFor(GJGameLevel* level) {
    if (!level) return "unknown";
    return safeFileName(std::string(level->m_levelName)) + "_" + std::to_string(level->m_levelID.value());
}

void LevelTest::saveResults() {
    auto arr = matjson::Value::array();
    for (auto const& e : events) {
        arr.push(matjson::makeObject({
            { "first", static_cast<int64_t>(e.first) },
            { "count", static_cast<int64_t>(e.count) },
            { "frame", static_cast<int64_t>(e.frame) },
            { "x", static_cast<double>(e.x) },
            { "percent", static_cast<double>(e.percent) },
            { "early", static_cast<int64_t>(e.early) },
            { "late", static_cast<int64_t>(e.late) },
            { "tested", e.tested },
        }));
    }
    auto root = matjson::makeObject({ { "level", levelKey }, { "events", arr } });
    auto path = Bot::get().macroDir() / (levelKey + ".fp.json");
    (void)geode::utils::file::writeString(path, root.dump(0));
}

void LevelTest::loadResults(std::string const& key) {
    if (key == levelKey && !events.empty()) return;
    auto path = Bot::get().macroDir() / (key + ".fp.json");
    auto text = geode::utils::file::readString(path);
    if (text.isErr()) return;
    auto parsed = matjson::parse(text.unwrap());
    if (parsed.isErr()) return;
    auto root = parsed.unwrap();
    auto arr = root["events"].asArray();
    if (arr.isErr()) return;
    events.clear();
    for (auto const& v : arr.unwrap()) {
        FPEvent e;
        e.first = static_cast<size_t>(v["first"].asInt().unwrapOr(0));
        e.count = static_cast<size_t>(v["count"].asInt().unwrapOr(1));
        e.frame = static_cast<uint32_t>(v["frame"].asInt().unwrapOr(0));
        e.x = static_cast<float>(v["x"].asDouble().unwrapOr(0.0));
        e.percent = static_cast<float>(v["percent"].asDouble().unwrapOr(0.0));
        e.early = static_cast<int>(v["early"].asInt().unwrapOr(0));
        e.late = static_cast<int>(v["late"].asInt().unwrapOr(0));
        e.tested = v["tested"].asBool().unwrapOr(false);
        events.push_back(e);
    }
    levelKey = key;
    this->rebuildList();
    status = this->resultText();
}

std::vector<std::pair<size_t, int>> LevelTest::mostDied(std::string const& key) const {
    std::vector<std::pair<size_t, int>> out;
    auto stats = Mod::get()->getSavedValue<matjson::Value>("deaths-" + key, matjson::Value::object());
    if (!stats.isObject()) return out;
    for (auto const& [k, v] : stats) {
        size_t idx = static_cast<size_t>(std::strtoul(k.c_str(), nullptr, 10));
        out.push_back({ idx, static_cast<int>(v.asInt().unwrapOr(0)) });
    }
    std::sort(out.begin(), out.end(), [](auto const& a, auto const& b) { return a.second > b.second; });
    if (out.size() > 3) out.resize(3);
    return out;
}

void LevelTest::start(PlayLayer* pl) {
    auto& bot = Bot::get();
    if (!pl || bot.macro.inputs.empty() || running) return;
    if (AutoSolve::get().running) return;
    bot.stop();

    events.clear();
    fpList.clear();
    auto const& in = bot.macro.inputs;
    for (size_t i = 0; i < in.size(); i++) {
        if (!events.empty() && events.back().frame == in[i].frame) {
            events.back().count++;
            continue;
        }
        FPEvent e;
        e.first = i;
        e.count = 1;
        e.frame = in[i].frame;
        events.push_back(e);
    }
    // the release at frame 0 that every recording starts with is not a click
    events.erase(std::remove_if(events.begin(), events.end(), [&](FPEvent const& e) {
        return e.frame == 0 && e.count == 1 && !in[e.first].down;
    }), events.end());

    levelKey = keyFor(pl->m_level);
    m_event = 0;
    m_inputIdx = 0;
    m_stage = Stage::Main;
    m_shift = 0;
    Sim::drop(m_eventCp);
    running = true;
    status = "Analyzing...";

    pl->resetLevelFromStart();
    FMODAudioEngine::sharedEngine()->pauseAllMusic(true);
}

void LevelTest::finish(PlayLayer* pl, std::string const& msg) {
    auto& sim = Sim::get();
    Sim::drop(m_eventCp);
    sim.active = false;
    running = false;
    this->rebuildList();
    this->saveResults();
    status = msg;
    Notification::create(msg, NotificationIcon::Success)->show();
    if (pl) pl->resetLevelFromStart();
}

void LevelTest::cancel(PlayLayer* pl, std::string const& why) {
    auto& sim = Sim::get();
    Sim::drop(m_eventCp);
    sim.active = false;
    running = false;
    status = why;
    Notification::create(why, NotificationIcon::Warning)->show();
    if (pl) pl->resetLevelFromStart();
}

// Presses every macro input that belongs to step `frame`.
// skipEvent: event whose inputs are not pressed at their own frame (they are shifted)
void LevelTest::applyInputsAt(PlayLayer* pl, uint32_t frame, size_t& idx, int skipEvent, int shiftEvent, int shift) {
    auto& sim = Sim::get();
    auto const& in = Bot::get().macro.inputs;
    size_t skipFirst = skipEvent >= 0 ? events[skipEvent].first : SIZE_MAX;
    size_t skipEnd = skipEvent >= 0 ? skipFirst + events[skipEvent].count : SIZE_MAX;
    while (idx < in.size() && in[idx].frame < frame) idx++;
    while (idx < in.size() && in[idx].frame == frame) {
        if (idx < skipFirst || idx >= skipEnd) sim.press(pl, in[idx].button, in[idx].player2, in[idx].down);
        idx++;
    }
    if (shiftEvent >= 0) {
        auto const& e = events[shiftEvent];
        if (static_cast<int64_t>(e.frame) + 2 * shift == static_cast<int64_t>(frame)) {
            for (size_t i = e.first; i < e.first + e.count; i++) sim.press(pl, in[i].button, in[i].player2, in[i].down);
        }
    }
}

static bool g_ltHoldAtCp = false;
static size_t g_ltIdxAtCp = 0;

bool LevelTest::runShift(PlayLayer* pl, int shift) {
    auto& sim = Sim::get();
    auto const& e = events[m_event];
    sim.load(pl, m_eventCp);
    sim.syncHold(pl, g_ltHoldAtCp);
    size_t idx = g_ltIdxAtCp;

    int64_t shifted = static_cast<int64_t>(e.frame) + 2 * shift;
    if (shifted < static_cast<int64_t>(Sim::frame(pl))) return false; // can't press before the checkpoint

    uint32_t horizon = e.frame + 2 * 120;
    if (m_event + 1 < events.size()) horizon = std::max(horizon, events[m_event + 1].frame + 2 * 30);
    horizon = std::min<uint32_t>(horizon, e.frame + 2 * 480);

    while (Sim::frame(pl) < horizon) {
        this->applyInputsAt(pl, Sim::frame(pl), idx, static_cast<int>(m_event), static_cast<int>(m_event), shift);
        if (!sim.step(pl)) return false;
        if (sim.completed || Sim::pastEnd(pl)) return true;
    }
    return true;
}

bool LevelTest::tick(PlayLayer* pl) {
    if (!running) return false;
    auto& sim = Sim::get();
    sim.active = true;
    int W = this->maxShift();
    auto deadline = Clock::now() + TICK_BUDGET;
    static size_t xIdx = 0;
    if (m_event == 0 && m_stage == Stage::Main && Sim::frame(pl) == 0) xIdx = 0;

    while (running && Clock::now() < deadline) {
        if (m_event >= events.size()) {
            this->finish(pl, fmt::format("Done: {} frame perfects", std::count_if(events.begin(), events.end(), [&](auto const& e) { return this->isFP(e); })));
            return true;
        }
        auto& e = events[m_event];
        uint32_t testStart = e.frame >= static_cast<uint32_t>(2 * W) ? e.frame - 2 * W : 0;

        if (m_stage == Stage::Main) {
            uint32_t f = Sim::frame(pl);
            // remember where every click happens
            while (xIdx < events.size() && events[xIdx].frame <= f) {
                events[xIdx].x = playerX(pl);
                events[xIdx].percent = percentAt(pl, events[xIdx].x);
                xIdx++;
            }
            if (f < testStart) {
                this->applyInputsAt(pl, f, m_inputIdx, -1, -1, 0);
                if (!sim.step(pl)) {
                    this->cancel(pl, fmt::format("The macro dies at {:.1f}%", percentAt(pl, playerX(pl))));
                    return true;
                }
                if (sim.completed || Sim::pastEnd(pl)) {
                    this->finish(pl, "Done (level end reached)");
                    return true;
                }
                continue;
            }
            // at the test start: save the state and try shifted clicks
            m_eventCp = sim.save(pl);
            if (!m_eventCp) {
                this->cancel(pl, "Could not create a checkpoint");
                return true;
            }
            g_ltHoldAtCp = Sim::holding(pl);
            g_ltIdxAtCp = m_inputIdx;
            m_stage = Stage::Early;
            m_shift = -1;
            continue;
        }

        bool ok = this->runShift(pl, m_shift);
        if (m_stage == Stage::Early) {
            if (ok) {
                e.early = -m_shift;
                if (-m_shift >= W) { e.cappedEarly = true; m_stage = Stage::Late; m_shift = 1; }
                else m_shift--;
            }
            else { m_stage = Stage::Late; m_shift = 1; }
            continue;
        }
        // late side
        if (ok) {
            e.late = m_shift;
            if (m_shift >= W) e.cappedLate = true;
            else { m_shift++; continue; }
        }
        // event done: back to the main line at the test start
        e.tested = true;
        sim.load(pl, m_eventCp);
        sim.syncHold(pl, g_ltHoldAtCp);
        m_inputIdx = g_ltIdxAtCp;
        Sim::drop(m_eventCp);
        m_stage = Stage::Main;
        m_event++;
        status = fmt::format("Analyzing... {}/{} clicks", m_event, events.size());
    }
    return true;
}

void LevelTest::onAttemptStart() {
    attemptInputs.clear();
}

void LevelTest::onUserInput(uint32_t frame, bool down) {
    attemptInputs.push_back({ frame, down });
}

int LevelTest::passedCount(PlayLayer* pl) const {
    float x = playerX(pl);
    int n = 0;
    for (auto i : fpList) if (events[i].x > 0.f && events[i].x < x) n++;
    return n;
}

void LevelTest::onDeath(PlayLayer* pl) {
    if (fpList.empty() || !pl || pl->m_isTestMode) return;
    if (keyFor(pl->m_level) != levelKey) return;
    uint32_t now = Sim::frame(pl);
    // the frame perfect closest before the death (within 1 second)
    int best = -1;
    for (auto i : fpList) {
        auto const& e = events[i];
        if (e.frame <= now + 8 && now - std::min(now, e.frame) <= 2 * 240) best = static_cast<int>(i);
    }
    if (best < 0) return;
    auto const& e = events[best];
    bool wantDown = Bot::get().macro.inputs[e.first].down;
    int bestDiff = INT_MAX;
    for (auto const& [f, d] : attemptInputs) {
        if (d != wantDown) continue;
        int diff = static_cast<int>(f) - static_cast<int>(e.frame);
        if (std::abs(diff) < std::abs(bestDiff)) bestDiff = diff;
    }
    // stats
    auto key = "deaths-" + levelKey;
    auto stats = Mod::get()->getSavedValue<matjson::Value>(key, matjson::Value::object());
    if (!stats.isObject()) stats = matjson::Value::object();
    auto pos = std::find(fpList.begin(), fpList.end(), static_cast<size_t>(best)) - fpList.begin();
    auto k = std::to_string(pos + 1);
    int64_t prev = stats.contains(k) ? stats[k].asInt().unwrapOr(0) : 0;
    stats[k] = matjson::Value(prev + 1);
    Mod::get()->setSavedValue(key, stats);

    if (!this->deathReport()) return;
    std::string msg;
    float frames = std::abs(bestDiff) / 2.f * static_cast<float>(this->fps()) / 240.f;
    if (bestDiff == INT_MAX || std::abs(bestDiff) > 2 * 60) msg = fmt::format("FP #{} ({:.0f}%): no click", pos + 1, e.percent);
    else if (bestDiff == 0) msg = fmt::format("FP #{} ({:.0f}%): perfect timing, other cause", pos + 1, e.percent);
    else msg = fmt::format("FP #{} ({:.0f}%): {:.1f} frames {}", pos + 1, e.percent, frames, bestDiff < 0 ? "early" : "late");
    Notification::create(msg, NotificationIcon::Info, 2.f)->show();
}

// =====================================================================
// Auto Solve
// =====================================================================

static constexpr size_t CP_EVERY = 16;

AutoSolve& AutoSolve::get() {
    static AutoSolve as;
    return as;
}

int AutoSolve::stepsPerDecision() const { return static_cast<int>(Mod::get()->getSavedValue<int64_t>("solve-k", 2)); }
void AutoSolve::setStepsPerDecision(int v) { Mod::get()->setSavedValue<int64_t>("solve-k", v); }

void AutoSolve::clearCps() {
    for (auto& [i, cp] : m_cps) Sim::drop(cp);
    m_cps.clear();
}

void AutoSolve::start(PlayLayer* pl) {
    if (!pl || running || LevelTest::get().running) return;
    Bot::get().stop();
    m_acts.clear();
    m_tried.clear();
    this->clearCps();
    m_valid = true; // right after the restart the game is at decision 0
    m_k = std::clamp(this->stepsPerDecision(), 1, 8);
    bestPercent = 0.f;
    tries = 0;
    solved = false;
    running = true;
    status = "Searching...";
    pl->resetLevelFromStart();
    FMODAudioEngine::sharedEngine()->pauseAllMusic(true);
    m_startFrame = Sim::frame(pl);
}

void AutoSolve::finish(PlayLayer* pl, std::string const& msg, bool ok) {
    this->clearCps();
    Sim::get().active = false;
    running = false;
    solved = ok;
    status = msg;
    Notification::create(msg, ok ? NotificationIcon::Success : NotificationIcon::Warning)->show();
    if (pl) pl->resetLevelFromStart();
}

void AutoSolve::cancel(PlayLayer* pl, std::string const& why) {
    this->finish(pl, why, false);
}

bool AutoSolve::restore(PlayLayer* pl) {
    auto& sim = Sim::get();
    size_t n = m_acts.size();
    auto it = m_cps.upper_bound(n);
    if (it == m_cps.begin()) return false;
    --it;
    size_t c = it->first;
    sim.load(pl, it->second);
    bool held = c > 0 ? m_acts[c - 1] != 0 : false;
    sim.syncHold(pl, held);
    for (size_t d = c; d < n; d++) {
        bool want = m_acts[d] != 0;
        if (want != held) sim.press(pl, 1, false, want);
        held = want;
        for (int i = 0; i < m_k; i++) {
            if (!sim.step(pl)) return false;
        }
    }
    m_valid = true;
    return true;
}

bool AutoSolve::runDecision(PlayLayer* pl, uint8_t act) {
    auto& sim = Sim::get();
    size_t n = m_acts.size();
    bool held = n > 0 ? m_acts[n - 1] != 0 : false;
    bool want = act != 0;
    if (want != held) sim.press(pl, 1, false, want);
    for (int i = 0; i < m_k; i++) {
        if (!sim.step(pl)) return false;
        if (sim.completed || Sim::pastEnd(pl)) return true;
    }
    return true;
}

void AutoSolve::buildMacro() {
    auto& bot = Bot::get();
    Macro m;
    m.framerate = 480.0;
    m.levelName = bot.macro.levelName;
    if (auto pl = PlayLayer::get(); pl && pl->m_level) {
        m.levelName = pl->m_level->m_levelName;
        m.levelID = pl->m_level->m_levelID.value();
    }
    bool held = false;
    for (size_t d = 0; d < m_acts.size(); d++) {
        bool want = m_acts[d] != 0;
        if (want != held) {
            m.inputs.push_back({ static_cast<uint32_t>(m_startFrame + d * m_k * 2), 1, false, want });
            held = want;
        }
    }
    if (held) m.inputs.push_back({ static_cast<uint32_t>(m_startFrame + m_acts.size() * m_k * 2), 1, false, false });
    bot.macro = std::move(m);
    bot.playIndex = 0;
}

bool AutoSolve::tick(PlayLayer* pl) {
    if (!running) return false;
    auto& sim = Sim::get();
    sim.active = true;
    auto deadline = Clock::now() + TICK_BUDGET;

    while (running && Clock::now() < deadline) {
        size_t n = m_acts.size();
        if (m_tried.size() < n + 1) m_tried.resize(n + 1, 0);
        uint8_t mask = m_tried[n];
        uint8_t prefer = n > 0 ? m_acts[n - 1] : 0;
        int act = -1;
        if (!(mask & (1 << prefer))) act = prefer;
        else if (!(mask & (1 << (1 - prefer)))) act = 1 - prefer;

        if (act < 0) {
            // both choices die here: go back one decision
            if (n == 0) {
                this->finish(pl, "Auto Solve could not find a way", false);
                return true;
            }
            m_tried.pop_back();
            m_acts.pop_back();
            m_valid = false;
            for (auto it = m_cps.upper_bound(n - 1); it != m_cps.end();) {
                Sim::drop(it->second);
                it = m_cps.erase(it);
            }
            if (tries > 4'000'000) {
                this->finish(pl, fmt::format("Stuck at {:.1f}%", bestPercent), false);
                return true;
            }
            continue;
        }
        m_tried[n] |= static_cast<uint8_t>(1 << act);

        if (!m_valid && !this->restore(pl)) {
            this->finish(pl, "Simulator error", false);
            return true;
        }
        if (n % CP_EVERY == 0 && !m_cps.contains(n)) {
            auto cp = sim.save(pl);
            if (!cp) {
                this->finish(pl, "Could not create a checkpoint", false);
                return true;
            }
            m_cps[n] = cp;
        }

        tries++;
        if (!this->runDecision(pl, static_cast<uint8_t>(act))) {
            m_valid = false;
            continue;
        }
        m_acts.push_back(static_cast<uint8_t>(act));
        m_tried.resize(n + 2, 0);
        m_valid = true;
        bestPercent = std::max(bestPercent, percentAt(pl, playerX(pl)));
        status = fmt::format("Searching... best {:.1f}%", bestPercent);

        if (sim.completed || Sim::pastEnd(pl)) {
            this->buildMacro();
            this->finish(pl, "Solved! Press Play in the Bot tab", true);
            return true;
        }
    }
    return true;
}

} // namespace bgb
