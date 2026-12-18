#include <Geode/Geode.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/modify/GJBaseGameLayer.hpp>
#include <Geode/modify/PlayerObject.hpp>
#include <cmath>
#include <string>

using namespace geode::prelude;

struct WindowStats {
    int w_10_17 = 0; // 10-17+
    int w_7_9 = 0;   // 7-9
    int w_5_6 = 0;   // 5-6
    int w_3_4 = 0;   // 3-4
    int w_2 = 0;     // 2
    int w_1 = 0;     // 1 (240Hz FP)
    int w_0_1 = 0;   // 0-1 (CBF / Sub-frame)

    double lastWindowFrames = -1.0;
    uint64_t currentTick = 0;
    uint64_t lastActionTick = 0;
    double subFrameOffset = 0.0;

    void reset() {
        w_10_17 = w_7_9 = w_5_6 = w_3_4 = w_2 = w_1 = w_0_1 = 0;
        lastWindowFrames = -1.0;
        currentTick = 0;
        lastActionTick = 0;
        subFrameOffset = 0.0;
    }

    void recordWindow(double frames) {
        lastWindowFrames = frames;
        if (frames >= 10.0) w_10_17++;
        else if (frames >= 7.0) w_7_9++;
        else if (frames >= 5.0) w_5_6++;
        else if (frames >= 3.0) w_3_4++;
        else if (frames >= 1.5) w_2++;
        else if (frames >= 0.99) w_1++;
        else w_0_1++;
    }
};

static WindowStats g_stats;

class $modify(MyPlayLayer, PlayLayer) {
    struct Fields {
        CCLabelBMFont* m_statsLabel = nullptr;
        CCLabelBMFont* m_fpsLabel = nullptr;
    };

    bool init(GJGameLevel* level, bool useReplay, bool dontCreateObjects) {
        if (!PlayLayer::init(level, useReplay, dontCreateObjects)) return false;

        g_stats.reset();
        if (!Mod::get()->getSettingValue<bool>("enabled")) return true;

        auto winSize = CCDirector::sharedDirector()->getWinSize();

        m_fields->m_statsLabel = CCLabelBMFont::create("", "chatFont.fnt");
        m_fields->m_statsLabel->setAnchorPoint({0.f, 1.f});
        m_fields->m_statsLabel->setPosition({10.f, winSize.height - 10.f});
        m_fields->m_statsLabel->setScale(0.65f);
        m_fields->m_statsLabel->setOpacity(215);
        this->addChild(m_fields->m_statsLabel, 1000);

        if (Mod::get()->getSettingValue<bool>("show-req-fps")) {
            m_fields->m_fpsLabel = CCLabelBMFont::create("Req. FPS: --", "bigFont.fnt");
            m_fields->m_fpsLabel->setAnchorPoint({0.f, 1.f});
            m_fields->m_fpsLabel->setPosition({10.f, winSize.height - 115.f});
            m_fields->m_fpsLabel->setScale(0.45f);
            m_fields->m_fpsLabel->setColor({100, 255, 100});
            this->addChild(m_fields->m_fpsLabel, 1000);
        }

        this->updateLabels();
        return true;
    }

    void resetLevel() {
        PlayLayer::resetLevel();
        g_stats.reset();
        this->updateLabels();
    }

    void updateLabels() {
        if (!m_fields->m_statsLabel) return;

        std::string text = fmt::format(
            "10-17+: {}\n"
            "7-9: {}\n"
            "5-6: {}\n"
            "3-4: {}\n"
            "2: {}\n"
            "1 (240FP): {}\n"
            "0-1 (CBF): {}",
            g_stats.w_10_17, g_stats.w_7_9, g_stats.w_5_6,
            g_stats.w_3_4, g_stats.w_2, g_stats.w_1, g_stats.w_0_1
        );
        m_fields->m_statsLabel->setString(text.c_str());

        if (!m_fields->m_fpsLabel) return;

        if (g_stats.lastWindowFrames < 0) {
            m_fields->m_fpsLabel->setString("Req. FPS: --");
            m_fields->m_fpsLabel->setColor({200, 200, 200});
        } else if (g_stats.lastWindowFrames < 1.0) {
            m_fields->m_fpsLabel->setString("Req. FPS: CBF (>240)");
            m_fields->m_fpsLabel->setColor({255, 80, 80});
        } else {
            int reqFps = static_cast<int>(std::ceil(240.0 / g_stats.lastWindowFrames));
            m_fields->m_fpsLabel->setString(fmt::format("Req. FPS: {}", reqFps).c_str());
            if (reqFps >= 240) m_fields->m_fpsLabel->setColor({255, 100, 100});
            else if (reqFps >= 120) m_fields->m_fpsLabel->setColor({255, 220, 100});
            else m_fields->m_fpsLabel->setColor({100, 255, 100});
        }
    }
};

class $modify(MyGameLayer, GJBaseGameLayer) {
    void processCommands(float dt) {
        GJBaseGameLayer::processCommands(dt);
        g_stats.currentTick++;
        g_stats.subFrameOffset = 0.0;
    }

    void update(float dt) {
        // Отслеживаем саб-фрейм смещение внутри тика 240 TPS (для CBF 0-1)
        g_stats.subFrameOffset += dt * 240.0;
        GJBaseGameLayer::update(dt);
    }

    void handleButton(bool down, int button, bool isPlayer1) {
        GJBaseGameLayer::handleButton(down, button, isPlayer1);

        if (!isPlayer1 || button != 1) return;

        // Учитываем только реальные взаимодействия (прыжок, орб, волна, корабль, НЛО, робот, паук, свинг)
        bool isValidAction = false;
        if (m_player1) {
            if (down) {
                isValidAction = m_player1->m_isOnGround || m_player1->m_isShip ||
                                m_player1->m_isBird || m_player1->m_isDart ||
                                m_player1->m_isSwing || m_player1->m_isSpider ||
                                m_player1->m_ringJumpRelated;
            } else {
                // Отпускание важно для волны и орбов-дэшей
                isValidAction = m_player1->m_isDart || m_player1->m_isDashing;
            }
        }

        if (isValidAction) {
            uint64_t deltaTicks = g_stats.currentTick - g_stats.lastActionTick;
            g_stats.lastActionTick = g_stats.currentTick;

            if (deltaTicks > 0 && deltaTicks <= 24) {
                double exactWindow = static_cast<double>(deltaTicks);
                // Если клик произошел с саб-фрейм смещением внутри одного тика
                if (deltaTicks == 1 && g_stats.subFrameOffset > 0.0 && g_stats.subFrameOffset < 0.99) {
                    exactWindow = g_stats.subFrameOffset;
                }

                g_stats.recordWindow(exactWindow);
                if (auto pl = typeinfo_cast<MyPlayLayer*>(PlayLayer::get())) {
                    pl->updateLabels();
                }
            }
        }
    }
};
