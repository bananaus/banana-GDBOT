#include "Bot.hpp"
#include "Msgpack.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>

using namespace geode::prelude;

namespace bgb {

Bot& Bot::get() {
    static Bot bot;
    return bot;
}

bool Bot::userSafeMode() const { return Mod::get()->getSavedValue<bool>("safe-mode", true); }
void Bot::setUserSafeMode(bool v) { Mod::get()->setSavedValue<bool>("safe-mode", v); }
bool Bot::showSafeLabel() const { return Mod::get()->getSavedValue<bool>("show-safe-label", true); }
void Bot::setShowSafeLabel(bool v) { Mod::get()->setSavedValue<bool>("show-safe-label", v); }
bool Bot::showStatusLabel() const { return Mod::get()->getSavedValue<bool>("show-status-label", true); }
void Bot::setShowStatusLabel(bool v) { Mod::get()->setSavedValue<bool>("show-status-label", v); }
int Bot::frameOffset() const { return static_cast<int>(Mod::get()->getSavedValue<int64_t>("frame-offset", 0)); }
void Bot::setFrameOffset(int v) { Mod::get()->setSavedValue<int64_t>("frame-offset", v); }
bool Bot::debugLog() const { return Mod::get()->getSavedValue<bool>("debug-log", false); }
void Bot::setDebugLog(bool v) { Mod::get()->setSavedValue<bool>("debug-log", v); }

void Bot::setCbfStepMode(bool on) {
    auto cbf = Loader::get()->getLoadedMod("syzzi.click_between_frames");
    if (!cbf) return;
    if (on) {
        if (cbfChanged) return;
        if (cbf->getSettingValue<bool>("soft-toggle") || cbf->getSettingValue<bool>("click-on-steps")) return;
        cbf->setSettingValue<bool>("click-on-steps", true);
        cbfChanged = true;
        log::info("CBF switched to Click on Steps while recording");
    }
    else if (cbfChanged) {
        cbf->setSettingValue<bool>("click-on-steps", false);
        cbfChanged = false;
    }
}

void Bot::startRecording() {
    state = State::Recording;
    macro.inputs.clear();
    macro.framerate = 480.0;
    playIndex = 0;
    this->setCbfStepMode(true);
}

void Bot::startPlaying() {
    this->setCbfStepMode(false);
    state = State::Playing;
    playIndex = 0;
    botUsedThisAttempt = true;
}

void Bot::stop() {
    this->setCbfStepMode(false);
    showcase = false;
    state = State::Idle;
    playIndex = 0;
}

void Bot::onReset(GJBaseGameLayer* layer, bool practice) {
    uint32_t frame = layer->m_gameState.m_currentProgress;

    if (state == State::Recording) {
        if (practice && frame > 0) {
            // respawned at a checkpoint: drop everything after it
            auto& in = macro.inputs;
            in.erase(
                std::remove_if(in.begin(), in.end(), [&](Input const& i) { return i.frame >= frame; }),
                in.end()
            );
            // the game releases the buttons on respawn
            for (int p = 0; p < 2; p++) {
                for (int b = 1; b <= 3; b++) {
                    for (auto it = in.rbegin(); it != in.rend(); ++it) {
                        if (it->button == b && it->player2 == (p == 1)) {
                            if (it->down) in.push_back({ frame, static_cast<uint8_t>(b), p == 1, false });
                            break;
                        }
                    }
                }
            }
        }
        else {
            macro.inputs.clear();
        }
        if (auto pl = PlayLayer::get(); pl && pl->m_level) {
            macro.levelName = pl->m_level->m_levelName;
            macro.levelID = pl->m_level->m_levelID.value();
        }
    }
    else if (state == State::Playing) {
        playIndex = 0;
        while (playIndex < macro.inputs.size() && macro.inputs[playIndex].frame < frame) playIndex++;
    }

    botUsedThisAttempt = (state == State::Playing);
    dtLogLeft = 8;
}

void Bot::record(uint32_t frame, int button, bool player2, bool down) {
    if (button < 1 || button > 3) return;
    macro.inputs.push_back({ frame, static_cast<uint8_t>(button), player2, down });
    if (this->debugLog()) {
        float x = 0.f;
        if (auto pl = PlayLayer::get(); pl && pl->m_player1) x = pl->m_player1->getPositionX();
        log::info("[rec] frame {} btn {} p2 {} down {} x {:.3f} inProcess {}", frame, button, player2, down, x, inProcess);
    }
}

void Bot::inject(GJBaseGameLayer* layer, uint32_t frame) {
    while (playIndex < macro.inputs.size() && macro.inputs[playIndex].frame <= frame) {
        auto const& in = macro.inputs[playIndex++];
        if (in.frame < frame) continue; // missed (should not happen), skip
        injecting = true;
        layer->handleButton(in.down, in.button, !in.player2);
        injecting = false;
        if (this->debugLog()) {
            float x = layer->m_player1 ? layer->m_player1->getPositionX() : 0.f;
            log::info("[play] frame {} btn {} p2 {} down {} x {:.3f}", in.frame, in.button, in.player2, in.down, x);
        }
    }
}

std::string safeFileName(std::string const& name) {
    std::string out;
    for (char c : name) {
        if (std::isalnum(static_cast<unsigned char>(c)) || c == '-' || c == '_' || c == ' ') out += c;
        else out += '_';
    }
    if (out.empty()) out = "macro";
    return out;
}

asp::fs::Path Bot::macroDir() const {
    auto dir = Mod::get()->getSaveDir() / "macros";
    (void)geode::utils::file::createDirectoryAll(dir);
    return dir;
}

static bool endsWith(std::string const& s, std::string const& end) {
    return s.size() >= end.size() && s.compare(s.size() - end.size(), end.size(), end) == 0;
}

std::vector<std::string> Bot::listMacros() const {
    std::vector<std::string> out;
    auto res = geode::utils::file::readDirectory(this->macroDir());
    if (res.isErr()) return out;
    for (auto const& p : res.unwrap()) {
        auto fn = p.filename();
        if (!fn) continue;
        std::string name(fn->string());
        if (endsWith(name, ".gdr") || endsWith(name, ".json")) out.push_back(name);
    }
    std::sort(out.begin(), out.end());
    return out;
}

Result<std::string> Bot::save(GJGameLevel* level) {
    if (macro.inputs.empty()) return Err("The macro has no inputs yet");
    std::string base = macro.levelName.empty() ? std::string("macro") : macro.levelName;
    if (level) base = std::string(level->m_levelName);
    std::string fileName = safeFileName(base) + ".gdr.json";

    auto inputs = matjson::Value::array();
    uint32_t last = 0;
    for (auto const& i : macro.inputs) {
        inputs.push(matjson::makeObject({
            { "frame", static_cast<int64_t>(i.frame) },
            { "btn", static_cast<int64_t>(i.button) },
            { "2p", i.player2 },
            { "down", i.down },
        }));
        last = std::max(last, i.frame);
    }
    auto root = matjson::makeObject({
        { "gameVersion", 2.2091 },
        { "description", "Recorded with banana-GDBOT" },
        { "version", 1.0 },
        { "duration", static_cast<double>(last) / macro.framerate },
        { "botInfo", matjson::makeObject({ { "name", "banana-GDBOT" }, { "version", "0.1.0" } }) },
        { "levelInfo", matjson::makeObject({ { "id", static_cast<int64_t>(macro.levelID) }, { "name", macro.levelName } }) },
        { "author", "bananaus" },
        { "seed", static_cast<int64_t>(0) },
        { "coins", static_cast<int64_t>(0) },
        { "ldm", false },
        { "platformer", false },
        { "framerate", macro.framerate },
        { "inputs", inputs },
    });
    auto path = this->macroDir() / fileName;
    auto res = geode::utils::file::writeString(path, root.dump(0));
    if (res.isErr()) return Err("Could not write the file");
    return Ok(fileName);
}

Result<> Bot::load(std::string const& fileName) {
    auto path = this->macroDir() / fileName;
    auto data = geode::utils::file::readBinary(path);
    if (data.isErr()) return Err("Could not read the file");
    auto bytes = data.unwrap();
    if (bytes.empty()) return Err("The file is empty");

    matjson::Value root;
    size_t start = 0;
    while (start < bytes.size() && std::isspace(bytes[start])) start++;
    if (start < bytes.size() && bytes[start] == '{') {
        std::string text(bytes.begin(), bytes.end());
        auto parsed = matjson::parse(text);
        if (parsed.isErr()) return Err("The JSON is broken");
        root = parsed.unwrap();
    }
    else {
        msgpack::Reader reader(bytes.data(), bytes.size());
        auto parsed = reader.read();
        if (!parsed) return Err("Unknown macro format");
        root = std::move(*parsed);
    }
    if (!root.isObject() || !root.contains("inputs")) return Err("No inputs in this macro");

    Macro m;
    m.framerate = root["framerate"].asDouble().unwrapOr(480.0);
    if (m.framerate <= 0) m.framerate = 480.0;
    if (root.contains("levelInfo")) {
        m.levelName = root["levelInfo"]["name"].asString().unwrapOr("");
        m.levelID = static_cast<int>(root["levelInfo"]["id"].asInt().unwrapOr(0));
    }
    double scale = 480.0 / m.framerate;
    int offset = this->frameOffset();
    auto arr = root["inputs"].asArray();
    if (arr.isErr()) return Err("Inputs are not a list");
    for (auto const& v : arr.unwrap()) {
        if (!v.isObject()) continue;
        int64_t frame = v["frame"].asInt().unwrapOr(-1);
        if (frame < 0) continue;
        int64_t btn = v.contains("btn") ? v["btn"].asInt().unwrapOr(1) : 1;
        bool p2 = v.contains("2p") ? v["2p"].asBool().unwrapOr(false) : false;
        bool down = v.contains("down") ? v["down"].asBool().unwrapOr(true) : true;
        int64_t f = static_cast<int64_t>(std::llround(static_cast<double>(frame) * scale)) + offset;
        if (f < 0) f = 0;
        m.inputs.push_back({ static_cast<uint32_t>(f), static_cast<uint8_t>(std::clamp<int64_t>(btn, 1, 3)), p2, down });
    }
    std::stable_sort(m.inputs.begin(), m.inputs.end(), [](Input const& a, Input const& b) { return a.frame < b.frame; });
    m.framerate = 480.0;
    macro = std::move(m);
    playIndex = 0;
    return Ok();
}

std::string Bot::statusText() const {
    switch (state) {
        case State::Recording: return fmt::format("REC  {} inputs", macro.inputs.size());
        case State::Playing: return fmt::format("PLAY  {} of {}", playIndex, macro.inputs.size());
        default: return fmt::format("Idle  ({} inputs loaded)", macro.inputs.size());
    }
}

} // namespace bgb
