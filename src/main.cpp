#include <Geode/Geode.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <array>
#include <vector>
#include <string>

using namespace geode::prelude;

constexpr std::array<float, 14> OFFSETS = { 8.f, 16.f, 24.f, 35.f, 50.f, 65.f, 80.f, 95.f, 110.f, 125.f, 140.f, 155.f, 170.f, 190.f };
constexpr std::array<float, 5> DURATIONS = { 6.f, 14.f, 30.f, 95.f, 210.f };

struct SmartJump {
    float crashX;
    size_t offsetIdx;
    size_t durIdx;
    float saveX;
    float saveY;
    double saveYVel;

    float triggerX() const { return crashX - OFFSETS[offsetIdx]; }
    float holdDist() const { return DURATIONS[durIdx]; }
};

class PathfinderBrain {
public:
    std::vector<SmartJump> path;
    size_t nextIdx = 0;
    float releaseX = 0.f;
    bool holding = false;
    int levelId = -1;
    int cooldownFrames = 0;

    static PathfinderBrain& get() {
        static PathfinderBrain instance;
        return instance;
    }

    std::string getMode() {
        return Mod::get()->getSettingValue<std::string>("mode");
    }

    void resetRun() {
        nextIdx = 0;
        releaseX = 0.f;
        holding = false;
        cooldownFrames = 0;
    }

    bool isValid(size_t idx) {
        float minX = (idx == 0) ? 10.f : path[idx - 1].triggerX() + 4.f;
        return path[idx].triggerX() > minX;
    }

    void tryNextCombination() {
        while (!path.empty()) {
            auto& last = path.back();
            if (++last.durIdx < DURATIONS.size()) {
                if (isValid(path.size() - 1)) return;
            }
            last.durIdx = 0;

            while (++last.offsetIdx < OFFSETS.size()) {
                if (isValid(path.size() - 1)) return;
            }
            path.pop_back();
        }
    }
};

class $modify(PathfinderPlayLayer, PlayLayer) {
    void setupHasCompleted() {
        PlayLayer::setupHasCompleted();

        auto& brain = PathfinderBrain::get();
        int id = m_level ? m_level->m_levelID.value() : -1;
        if (brain.levelId != id) {
            brain.path.clear();
            brain.levelId = id;
        }
        brain.resetRun();

        auto winSize = CCDirector::sharedDirector()->getWinSize();
        auto menu = CCMenu::create();
        menu->setPosition({0.f, 0.f});
        this->addChild(menu, 100);

        std::string label = "PF: " + brain.getMode();
        auto spr = ButtonSprite::create(label.c_str(), 95, true, "bigFont.fnt", "GJ_button_01.png", 24.f, 0.42f);
        auto btn = CCMenuItemSpriteExtra::create(spr, this, menu_selector(PathfinderPlayLayer::onTogglePF));
        btn->setPosition({62.f, winSize.height - 22.f});
        menu->addChild(btn);
    }

    void onTogglePF(CCObject* sender) {
        auto& brain = PathfinderBrain::get();
        std::string current = brain.getMode();
        std::string next = "Learn (Noclip)";
        if (current == "Learn (Noclip)") next = "Playback";
        else if (current == "Playback") next = "Off";

        Mod::get()->setSettingValue<std::string>("mode", next);
        brain.resetRun();

        auto btn = static_cast<CCMenuItemSpriteExtra*>(sender);
        std::string label = "PF: " + next;
        auto newSpr = ButtonSprite::create(label.c_str(), 95, true, "bigFont.fnt", "GJ_button_01.png", 24.f, 0.42f);
        btn->setNormalImage(newSpr);
    }

    void resetLevel() {
        PathfinderBrain::get().holding = false;
        PlayLayer::resetLevel();
        PathfinderBrain::get().resetRun();
    }

    void releaseJump() {
        auto& brain = PathfinderBrain::get();
        if (!brain.holding) return;
        this->handleButton(false, 1, true);
        brain.holding = false;
    }

    void destroyPlayer(PlayerObject* player, GameObject* object) {
        auto& brain = PathfinderBrain::get();
        std::string mode = brain.getMode();

        if (mode == "Learn (Noclip)" && player == m_player1) {
            if (brain.cooldownFrames > 0) return;

            this->releaseJump();
            float hitX = player->getPositionX();

            if (!brain.path.empty() && hitX <= brain.path.back().crashX + 10.f) {
                brain.tryNextCombination();
            } else {
                brain.path.push_back({
                    hitX,
                    0,
                    0,
                    std::max(10.f, hitX - 210.f),
                    player->getPositionY() + 25.f,
                    0.0
                });
                while (brain.path.back().offsetIdx < OFFSETS.size() && !brain.isValid(brain.path.size() - 1)) {
                    brain.path.back().offsetIdx++;
                }
                if (brain.path.back().offsetIdx == OFFSETS.size()) {
                    brain.path.pop_back();
                    brain.tryNextCombination();
                }
            }

            if (!brain.path.empty()) {
                const auto& targetJump = brain.path.back();
                float backX = std::max(10.f, targetJump.triggerX() - 35.f);
                player->setPosition({backX, targetJump.saveY});
                player->m_yVelocity = targetJump.saveYVel;
                brain.nextIdx = brain.path.size() - 1;
            } else {
                player->setPosition({10.f, player->getPositionY() + 30.f});
                brain.nextIdx = 0;
            }

            brain.cooldownFrames = 8;
            return;
        }

        PlayLayer::destroyPlayer(player, object);
    }

    void postUpdate(float dt) {
        auto& brain = PathfinderBrain::get();
        std::string mode = brain.getMode();

        if (mode != "Off" && m_player1) {
            m_isTestMode = true;

            if (brain.cooldownFrames > 0) {
                brain.cooldownFrames--;
            }

            float x = m_player1->getPositionX();

            if (brain.holding && x >= brain.releaseX) {
                this->releaseJump();
            }

            if (brain.nextIdx < brain.path.size() && x >= brain.path[brain.nextIdx].triggerX()) {
                this->releaseJump();
                this->handleButton(true, 1, true);
                brain.holding = true;
                brain.releaseX = x + brain.path[brain.nextIdx].holdDist();
                brain.nextIdx++;
            }
        }

        PlayLayer::postUpdate(dt);
    }
};
