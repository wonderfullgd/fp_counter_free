#include <Geode/Geode.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/modify/GJBaseGameLayer.hpp>
#include <Geode/modify/PauseLayer.hpp>
#include <array>
#include <vector>
#include <cmath>
#include <algorithm>
#include <string>
using namespace geode::prelude;
struct MacroInput { uint64_t tick; bool down; int button; float playerX; float playerY; double calculatedWindow = -1.0; bool triggered = false; };
struct CounterState {
    bool isRecording = false; bool hasMacro = false; int levelID = 0;
    std::vector<MacroInput> macro; std::array<int, 7> counts = {0, 0, 0, 0, 0, 0, 0};
    double lastWindowFrames = -1.0; uint64_t currentTick = 0;
    void resetAttempt() { counts.fill(0); lastWindowFrames = -1.0; currentTick = 0; for (auto& inp : macro) inp.triggered = false; if (isRecording) { macro.clear(); hasMacro = false; } }
    void clearMacro() { isRecording = false; hasMacro = false; macro.clear(); counts.fill(0); lastWindowFrames = -1.0; }
    void recordWindow(double frames) {
        lastWindowFrames = frames;
        if (frames < 0.99) counts[0]++; else if (frames < 1.5) counts[1]++; else if (frames < 3.0) counts[2]++;
        else if (frames < 5.0) counts[3]++; else if (frames < 7.0) counts[4]++; else if (frames < 10.0) counts[5]++; else counts[6]++;
    }
    void analyzeMacro(PlayLayer* pl) {
        if (macro.empty() || !pl) return;
        for (size_t i = 0; i < macro.size(); i++) {
            auto& inp = macro[i]; if (!inp.down) continue;
            float minHazardDist = 999.0f;
            if (pl->m_objects) {
                CCObject* obj = nullptr;
                CCARRAY_FOREACH(pl->m_objects, obj) {
                    auto gameObj = static_cast<GameObject*>(obj);
                    if (gameObj && gameObj->m_objectType == GameObjectType::Hazard) {
                        float dx = std::abs(gameObj->getPositionX() - inp.playerX);
                        float dy = std::abs(gameObj->getPositionY() - inp.playerY);
                        if (dx < 90.0f && dy < 90.0f) { float dist = std::sqrt(dx * dx + dy * dy); if (dist < minHazardDist) minHazardDist = dist; }
                    }
                }
            }
            uint64_t tickGap = (i + 1 < macro.size()) ? std::max<uint64_t>(1, macro[i + 1].tick - inp.tick) : 24;
            double hazardWindow = (minHazardDist < 90.0f) ? std::max(0.5, (minHazardDist - 14.0) / 2.2) : 14.0;
            double finalWindow = std::min(hazardWindow, static_cast<double>(tickGap));
            if (finalWindow >= 1.0) finalWindow = std::round(finalWindow);
            inp.calculatedWindow = std::clamp(finalWindow, 0.5, 20.0);
        }
        isRecording = false; hasMacro = true;
    }
};
static CounterState g_state;
class $modify(MyPlayLayer, PlayLayer) {
    struct Fields { std::array<CCLabelBMFont*, 7> m_valLabels{}; CCLabelBMFont* m_msLabel = nullptr; CCLabelBMFont* m_hzLabel = nullptr; CCLabelBMFont* m_recBadge = nullptr; };
    bool init(GJGameLevel* level, bool useReplay, bool dontCreateObjects) {
        if (!PlayLayer::init(level, useReplay, dontCreateObjects)) return false;
        if (level && g_state.levelID != level->m_levelID) { g_state.levelID = level->m_levelID; g_state.clearMacro(); }
        g_state.resetAttempt();
        if (!Mod::get()->getSettingValue<bool>("enabled")) return true;
        auto winSize = CCDirector::sharedDirector()->getWinSize();
        float startX = static_cast<float>(Mod::get()->getSettingValue<double>("offset-x"));
        float topOffset = static_cast<float>(Mod::get()->getSettingValue<double>("offset-y"));
        float scale = static_cast<float>(Mod::get()->getSettingValue<double>("scale"));
        GLubyte opacity = static_cast<GLubyte>(Mod::get()->getSettingValue<int64_t>("opacity"));
        const std::array<const char*, 7> names = {"0-1:", "1:", "2:", "3-4:", "5-6:", "7-9:", "10-17+:"};
        const std::array<ccColor3B, 7> colors = {{{255,65,65},{255,115,55},{255,175,50},{255,235,80},{140,255,120},{90,230,255},{110,190,255}}};
        float lineHeight = 32.0f * scale; float valueColX = startX + (145.0f * scale);
        for (int i = 0; i < 7; i++) {
            float yPos = winSize.height - topOffset - (i * lineHeight);
            auto nameLbl = CCLabelBMFont::create(names[i], "bigFont.fnt");
            nameLbl->setAnchorPoint({0.f, 1.f}); nameLbl->setPosition({startX, yPos}); nameLbl->setScale(scale); nameLbl->setColor(colors[i]); nameLbl->setOpacity(opacity);
            this->addChild(nameLbl, 1000);
            auto valLbl = CCLabelBMFont::create("0", "bigFont.fnt");
            valLbl->setAnchorPoint({0.f, 1.f}); valLbl->setPosition({valueColX, yPos}); valLbl->setScale(scale); valLbl->setColor({255,255,255}); valLbl->setOpacity(opacity);
            this->addChild(valLbl, 1000); m_fields->m_valLabels[i] = valLbl;
        }
        m_fields->m_recBadge = CCLabelBMFont::create("REC MACRO...", "bigFont.fnt");
        m_fields->m_recBadge->setAnchorPoint({0.5f, 1.f}); m_fields->m_recBadge->setPosition({winSize.width / 2.f, winSize.height - 26.f});
        m_fields->m_recBadge->setScale(0.35f); m_fields->m_recBadge->setColor({255,60,60}); m_fields->m_recBadge->setVisible(g_state.isRecording);
        this->addChild(m_fields->m_recBadge, 1000);
        if (Mod::get()->getSettingValue<bool>("show-ms-hz")) {
            m_fields->m_msLabel = CCLabelBMFont::create("-- MS", "bigFont.fnt");
            m_fields->m_msLabel->setAnchorPoint({1.f, 1.f}); m_fields->m_msLabel->setPosition({winSize.width - 12.f, winSize.height - 26.f});
            m_fields->m_msLabel->setScale(scale * 1.05f); m_fields->m_msLabel->setColor({110,255,90}); m_fields->m_msLabel->setOpacity(opacity);
            this->addChild(m_fields->m_msLabel, 1000);
            m_fields->m_hzLabel = CCLabelBMFont::create("-- Hz", "bigFont.fnt");
            m_fields->m_hzLabel->setAnchorPoint({1.f, 1.f}); m_fields->m_hzLabel->setPosition({winSize.width - 12.f, winSize.height - 26.f - (32.f * scale)});
            m_fields->m_hzLabel->setScale(scale * 0.8f); m_fields->m_hzLabel->setColor({235,235,235}); m_fields->m_hzLabel->setOpacity(opacity);
            this->addChild(m_fields->m_hzLabel, 1000);
        }
        this->updateLabels(); return true;
    }
    void resetLevel() { if (g_state.isRecording && !g_state.macro.empty()) g_state.analyzeMacro(this); PlayLayer::resetLevel(); g_state.resetAttempt(); this->updateLabels(); }
    void levelComplete() { if (g_state.isRecording && !g_state.macro.empty()) g_state.analyzeMacro(this); PlayLayer::levelComplete(); }
    void updateLabels() {
        if (m_fields->m_recBadge) m_fields->m_recBadge->setVisible(g_state.isRecording);
        for (int i = 0; i < 7; i++) if (m_fields->m_valLabels[i]) m_fields->m_valLabels[i]->setString(std::to_string(g_state.counts[i]).c_str());
        if (!m_fields->m_msLabel || !m_fields->m_hzLabel) return;
        if (g_state.lastWindowFrames < 0) { m_fields->m_msLabel->setString("-- MS"); m_fields->m_msLabel->setColor({180,180,180}); m_fields->m_hzLabel->setString(g_state.hasMacro ? "Macro Ready" : "No Macro"); }
        else {
            double ms = (g_state.lastWindowFrames / 240.0) * 1000.0;
            m_fields->m_msLabel->setString(fmt::format("{:.3f} MS", ms).c_str());
            if (g_state.lastWindowFrames < 1.0) { m_fields->m_msLabel->setColor({255,75,75}); m_fields->m_hzLabel->setString("CBF (>240 Hz)"); }
            else {
                int reqHz = static_cast<int>(std::ceil(240.0 / g_state.lastWindowFrames));
                m_fields->m_hzLabel->setString(fmt::format("{} Hz", reqHz).c_str());
                if (reqHz >= 240) m_fields->m_msLabel->setColor({255,85,85}); else if (reqHz >= 120) m_fields->m_msLabel->setColor({255,210,75}); else m_fields->m_msLabel->setColor({110,255,90});
            }
        }
    }
};
class $modify(MyGameLayer, GJBaseGameLayer) {
    void processCommands(float dt, bool isHalfTick, bool isLastTick) {
        GJBaseGameLayer::processCommands(dt, isHalfTick, isLastTick);
        if (!isHalfTick) {
            g_state.currentTick++;
            if (g_state.hasMacro && !g_state.isRecording && m_player1) {
                float px = m_player1->getPositionX(); bool updated = false;
                for (auto& inp : g_state.macro) { if (!inp.triggered && inp.down && inp.calculatedWindow > 0 && px >= inp.playerX) { inp.triggered = true; g_state.recordWindow(inp.calculatedWindow); updated = true; } }
                if (updated) if (auto pl = static_cast<MyPlayLayer*>(PlayLayer::get())) pl->updateLabels();
            }
        }
    }
    void handleButton(bool down, int button, bool isPlayer1) {
        GJBaseGameLayer::handleButton(down, button, isPlayer1);
        if (!isPlayer1 || button != 1 || !m_player1) return;
        if (g_state.isRecording) g_state.macro.push_back({g_state.currentTick, down, button, m_player1->getPositionX(), m_player1->getPositionY(), -1.0, false});
    }
};
class CounterPopup : public FLAlertLayer {
protected:
    CCLabelBMFont* m_statusLabel = nullptr;
    bool init() override {
        if (!FLAlertLayer::init(150)) return false;
        auto winSize = CCDirector::sharedDirector()->getWinSize();
        auto bg = CCScale9Sprite::create("GJ_square01.png"); bg->setContentSize({270.f, 215.f}); bg->setPosition(winSize / 2.f); m_mainLayer->addChild(bg);
        auto title = CCLabelBMFont::create("FP Window Counter", "bigFont.fnt"); title->setPosition({winSize.width / 2.f, winSize.height / 2.f + 86.f}); title->setScale(0.55f); m_mainLayer->addChild(title);
        m_statusLabel = CCLabelBMFont::create("", "goldFont.fnt"); m_statusLabel->setPosition({winSize.width / 2.f, winSize.height / 2.f + 58.f}); m_statusLabel->setScale(0.55f); m_mainLayer->addChild(m_statusLabel);
        auto menu = CCMenu::create(); menu->setPosition(winSize / 2.f); m_mainLayer->addChild(menu);
        auto closeBtn = CCMenuItemSpriteExtra::create(CCSprite::createWithSpriteFrameName("GJ_closeBtn_001.png"), this, menu_selector(CounterPopup::onClose)); closeBtn->setPosition({-128.f, 100.f}); closeBtn->setScale(0.8f); menu->addChild(closeBtn);
        auto recBtn = CCMenuItemSpriteExtra::create(ButtonSprite::create("Record Macro", "goldFont.fnt", "GJ_button_01.png", 0.7f), this, menu_selector(CounterPopup::onRecord)); recBtn->setPosition({0.f, 22.f}); menu->addChild(recBtn);
        auto calcBtn = CCMenuItemSpriteExtra::create(ButtonSprite::create("Calculate Frames", "goldFont.fnt", "GJ_button_02.png", 0.7f), this, menu_selector(CounterPopup::onCalculate)); calcBtn->setPosition({0.f, -22.f}); menu->addChild(calcBtn);
        auto clrBtn = CCMenuItemSpriteExtra::create(ButtonSprite::create("Clear Macro", "goldFont.fnt", "GJ_button_06.png", 0.7f), this, menu_selector(CounterPopup::onClear)); clrBtn->setPosition({0.f, -66.f}); menu->addChild(clrBtn);
        this->refreshStatus(); this->setKeypadEnabled(true); return true;
    }
    void refreshStatus() {
        if (!m_statusLabel) return;
        if (g_state.isRecording) m_statusLabel->setString(fmt::format("Status: RECORDING ({} clicks)", g_state.macro.size()).c_str());
        else if (g_state.hasMacro) m_statusLabel->setString(fmt::format("Status: READY ({} clicks)", g_state.macro.size()).c_str());
        else m_statusLabel->setString("Status: NO MACRO");
    }
    void onClose(CCObject*) { this->setKeypadEnabled(false); this->removeFromParentAndCleanup(true); }
    void keyBackClicked() override { this->onClose(nullptr); }
    void onRecord(CCObject*) { g_state.clearMacro(); g_state.isRecording = true; this->refreshStatus(); if (auto pl = static_cast<MyPlayLayer*>(PlayLayer::get())) pl->updateLabels(); Notification::create("Recording started! Restart & play.", NotificationIcon::Success)->show(); }
    void onCalculate(CCObject*) { if (g_state.macro.empty()) { Notification::create("Record a macro first!", NotificationIcon::Error)->show(); return; } if (auto pl = static_cast<MyPlayLayer*>(PlayLayer::get())) { g_state.analyzeMacro(pl); pl->updateLabels(); this->refreshStatus(); Notification::create("Frames calculated!", NotificationIcon::Success)->show(); } }
    void onClear(CCObject*) { g_state.clearMacro(); this->refreshStatus(); if (auto pl = static_cast<MyPlayLayer*>(PlayLayer::get())) pl->updateLabels(); Notification::create("Macro cleared.", NotificationIcon::Info)->show(); }
public:
    static CounterPopup* create() { auto ret = new CounterPopup(); if (ret->init()) { ret->autorelease(); return ret; } delete ret; return nullptr; }
};
class $modify(MyPauseLayer, PauseLayer) {
    void customSetup() {
        PauseLayer::customSetup();
        auto menu = CCMenu::create(); menu->setPosition({0.f, 0.f}); this->addChild(menu, 100);
        auto spr = CCSprite::createWithSpriteFrameName("GJ_timeIcon_001.png"); spr->setScale(1.1f);
        auto btn = CCMenuItemSpriteExtra::create(spr, this, menu_selector(MyPauseLayer::onOpenCounter)); btn->setPosition({35.f, 35.f}); menu->addChild(btn);
    }
    void onOpenCounter(CCObject*) { CounterPopup::create()->show(); }
};
