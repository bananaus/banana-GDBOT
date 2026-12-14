// Banana main menu: banana-coloured background/ground and only the player's own icons flying around.
#include <Geode/Geode.hpp>
#include <Geode/modify/MenuGameLayer.hpp>
#include <unordered_map>

using namespace geode::prelude;

namespace {
    const ccColor3B BANANA_BG {255, 204, 51};
    const ccColor3B BANANA_GROUND {214, 158, 24};

    bool bananaMenu() { return Mod::get()->getSettingValue<bool>("banana-menu"); }
    bool ownIcons() { return Mod::get()->getSettingValue<bool>("menu-own-icons"); }
}

class $modify(BananaMenuGameLayer, MenuGameLayer) {
    struct Fields {
        PlayerObject* lastPlayer = nullptr;
        float lastX = 1e9f;
        int lastMode = -1;
        std::unordered_map<PlayerObject*, int> seen;   // other icons (e.g. Icon Ninja) -> mode they were given
    };

    void collectPlayers(CCNode* node, std::vector<PlayerObject*>& out, int depth = 0) {
        if (!node || depth > 8) return;
        auto children = node->getChildren();
        if (!children) return;
        for (auto child : CCArrayExt<CCNode*>(children)) {
            if (auto po = typeinfo_cast<PlayerObject*>(child)) out.push_back(po);
            else this->collectPlayers(child, out, depth + 1);
        }
    }

    // every icon flying around the menu (also ones added by other mods) gets the player's own icon once
    void ownAllPlayers() {
        if (!ownIcons()) return;
        auto f = m_fields.self();
        std::vector<PlayerObject*> players;
        CCNode* root = CCDirector::get()->getRunningScene();
        this->collectPlayers(root ? root : static_cast<CCNode*>(this), players);
        std::unordered_map<PlayerObject*, int> now;
        for (auto po : players) {
            if (po == m_playerObject) continue;
            int mode = modeOf(po);
            auto it = f->seen.find(po);
            if (it == f->seen.end() || it->second != mode) applyIconsTo(po);
            now[po] = mode;
        }
        f->seen.swap(now);
    }

    static int modeOf(PlayerObject* p) {
        return (p->m_isShip ? 1 : 0) | (p->m_isBall ? 2 : 0) | (p->m_isBird ? 4 : 0) | (p->m_isDart ? 8 : 0) |
               (p->m_isRobot ? 16 : 0) | (p->m_isSpider ? 32 : 0) | (p->m_isSwing ? 64 : 0);
    }

    // the game can respawn the menu player without going through resetPlayer, so watch for it every frame
    void watchPlayer() {
        if (!ownIcons() || !m_playerObject) return;
        auto f = m_fields.self();
        auto p = m_playerObject;
        float x = p->getPositionX();
        int mode = modeOf(p);
        if (p != f->lastPlayer || mode != f->lastMode || x < f->lastX - 40.f) this->applyOwnIcons();
        f->lastPlayer = p; f->lastX = x; f->lastMode = mode;
    }
    ccColor3B getBGColor(int index) {
        if (bananaMenu()) return BANANA_BG;
        return MenuGameLayer::getBGColor(index);
    }

    void applyBanana() {
        if (!bananaMenu()) return;
        if (m_backgroundSprite) {
            m_backgroundSprite->stopAllActions();
            m_backgroundSprite->setColor(BANANA_BG);
        }
        if (m_groundLayer) {
            m_groundLayer->updateGround01Color(BANANA_GROUND);
            m_groundLayer->updateGround02Color(BANANA_GROUND);
        }
    }

    bool init() {
        if (!MenuGameLayer::init()) return false;
        this->applyBanana();
        return true;
    }

    void updateColor(float dt) {
        MenuGameLayer::updateColor(dt);
        this->applyBanana();
    }

    void update(float dt) {
        MenuGameLayer::update(dt);
        this->applyBanana();
        this->watchPlayer();
        this->ownAllPlayers();
    }

    void resetPlayer() {
        MenuGameLayer::resetPlayer();
        this->applyOwnIcons();
    }

    void applyOwnIcons() {
        if (!ownIcons() || !m_playerObject) return;
        applyIconsTo(m_playerObject);
    }

    static void applyIconsTo(PlayerObject* p) {
        auto gm = GameManager::get();
        p->updatePlayerFrame(gm->getPlayerFrame());
        if (p->m_isShip) p->updatePlayerShipFrame(gm->getPlayerShip());
        else if (p->m_isBall) p->updatePlayerRollFrame(gm->getPlayerBall());
        else if (p->m_isBird) p->updatePlayerBirdFrame(gm->getPlayerBird());
        else if (p->m_isDart) p->updatePlayerDartFrame(gm->getPlayerDart());
        else if (p->m_isRobot) p->createRobot(gm->getPlayerRobot());
        else if (p->m_isSpider) p->createSpider(gm->getPlayerSpider());
        else if (p->m_isSwing) p->updatePlayerSwingFrame(gm->getPlayerSwing());
        p->setColor(gm->colorForIdx(gm->getPlayerColor()));
        p->setSecondColor(gm->colorForIdx(gm->getPlayerColor2()));
        p->m_hasGlow = gm->getPlayerGlow();
        if (p->m_hasGlow) p->enableCustomGlowColor(gm->colorForIdx(gm->getPlayerGlowColor()));
        else p->disableCustomGlowColor();
        p->updateGlowColor();
        p->updatePlayerGlow();
    }
};
