// Silicate macro bot: Geode layer. Recording/replay logic lives in core/macro.hpp (natively tested).
//
// Accuracy model: the game is paced by a fixed-step clock (240 ticks/s) so physics never depends on
// the display frame rate, and every input is stored against a physics-tick index. Replay injects the
// same input at the same tick, and real input is blocked while a macro plays.
#include <Geode/Geode.hpp>
#include <Geode/modify/CCScheduler.hpp>
#include <Geode/modify/GJBaseGameLayer.hpp>
#include <Geode/modify/PauseLayer.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/ui/Popup.hpp>
#include <Geode/ui/TextInput.hpp>
#include <Geode/utils/file.hpp>

#include <filesystem>

#include "core/macro.hpp"

using namespace geode::prelude;

namespace {

enum class Mode { Idle, Record, Play };

struct State {
    Mode mode = Mode::Idle;
    silicate::Macro macro;
    size_t cursor = 0;
    uint32_t tick = 0;                 // physics tick since level start (or since the practice checkpoint)
    std::vector<uint32_t> checkpoints;  // tick at each practice checkpoint
    silicate::StepClock clock;
    bool injecting = false;
    bool stepper = false;
    int stepRequests = 0;
    bool lockFps = true;               // fixed-step clock even when idle, so recording matches replay
    std::string name = "macro";
} S;

bool fixedActive() { return S.mode != Mode::Idle || S.stepper || S.clock.speed != 1.0; }

std::filesystem::path macroDir() {
    auto dir = Mod::get()->getSaveDir() / "macros";
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    return dir;
}

std::string safeName(std::string n) {
    for (auto& c : n) if (!(std::isalnum((unsigned char)c) || c == '-' || c == '_')) c = '_';
    return n.empty() ? "macro" : n;
}

void restartLevel() {
    if (auto pl = PlayLayer::get()) pl->resetLevel();
}

void stopMacro() { S.mode = Mode::Idle; }

}  // namespace

// ---- fixed-step pacing ------------------------------------------------------------------------

class $modify(SilicateScheduler, CCScheduler) {
    void update(float dt) {
        if (!PlayLayer::get() || !fixedActive()) {
            S.clock.acc = 0;
            return CCScheduler::update(dt);
        }
        S.clock.tps = S.macro.tps;
        uint32_t n = S.clock.advance(dt);
        float step = 1.f / (float)S.clock.tps;
        for (uint32_t i = 0; i < n; ++i) CCScheduler::update(step);
    }
};

// ---- tick counter, input record/replay --------------------------------------------------------

class $modify(SilicateBaseLayer, GJBaseGameLayer) {
    void processCommands(float dt) {
        auto* self = static_cast<SilicateBaseLayer*>(static_cast<GJBaseGameLayer*>(this));
        if (S.mode == Mode::Play && typeinfo_cast<PlayLayer*>(this)) {
            S.injecting = true;
            S.macro.at(S.cursor, S.tick, [&](silicate::Action const& a) {
                self->GJBaseGameLayer::handleButton(a.down, a.button, a.p1);
            });
            S.injecting = false;
        }
        GJBaseGameLayer::processCommands(dt);
        if (typeinfo_cast<PlayLayer*>(this)) ++S.tick;
    }

    void handleButton(bool down, int button, bool isPlayer1) {
        if (typeinfo_cast<PlayLayer*>(this)) {
            if (S.mode == Mode::Play && !S.injecting) return;  // macro owns the input
            if (S.mode == Mode::Record) S.macro.record(S.tick, (uint8_t)button, down, isPlayer1);
        }
        GJBaseGameLayer::handleButton(down, button, isPlayer1);
    }
};

// ---- level lifecycle --------------------------------------------------------------------------

class $modify(SilicatePlayLayer, PlayLayer) {
    bool init(GJGameLevel* level, bool useReplay, bool dontCreateObjects) {
        if (!PlayLayer::init(level, useReplay, dontCreateObjects)) return false;
        S.tick = 0;
        S.cursor = 0;
        S.checkpoints.clear();
        S.stepRequests = 0;
        S.mode = Mode::Idle;

        auto menu = CCMenu::create();
        menu->setID("silicate-step-menu"_spr);
        auto btn = CCMenuItemSpriteExtra::create(ButtonSprite::create("Step", 40, true, "bigFont.fnt", "GJ_button_01.png", 24.f, 0.5f),
                                                 this, menu_selector(SilicatePlayLayer::onStep));
        btn->setID("silicate-step"_spr);
        menu->addChild(btn);
        auto win = CCDirector::get()->getWinSize();
        menu->setPosition({win.width - 40.f, 24.f});
        menu->setZOrder(100);
        this->addChild(menu);
        this->schedule(schedule_selector(SilicatePlayLayer::updateStepButton));
        return true;
    }

    void updateStepButton(float) {
        if (auto m = this->getChildByID("silicate-step-menu"_spr)) m->setVisible(S.stepper);
    }

    void onStep(CCObject*) { ++S.stepRequests; }

    void update(float dt) {
        if (S.stepper) {
            if (S.stepRequests <= 0) return;  // frozen: UI keeps running, the game does not
            --S.stepRequests;
        }
        PlayLayer::update(dt);
    }

    CheckpointObject* createCheckpoint() {
        auto cp = PlayLayer::createCheckpoint();
        if (cp) S.checkpoints.push_back(S.tick);
        return cp;
    }

    void resetLevel() {
        PlayLayer::resetLevel();
        size_t n = m_checkpointArray ? m_checkpointArray->count() : 0;
        if (!m_isPracticeMode) n = 0;
        if (S.checkpoints.size() > n) S.checkpoints.resize(n);
        S.tick = (n > 0 && S.checkpoints.size() == n) ? S.checkpoints.back() : 0;
        S.cursor = 0;
        S.clock.acc = 0;
        if (S.mode == Mode::Record) {
            S.macro.truncate(S.tick);  // rewinding to a checkpoint discards the inputs after it
        } else if (S.mode == Mode::Play && S.tick > 0) {
            // resuming mid-level: restore buttons the macro was holding at that tick
            S.injecting = true;
            for (uint8_t b = 1; b <= 3; ++b)
                for (bool p1 : {true, false})
                    if (S.macro.held(b, p1, S.tick)) GJBaseGameLayer::handleButton(true, b, p1);
            S.injecting = false;
        }
    }

    void levelComplete() {
        PlayLayer::levelComplete();
        if (S.mode == Mode::Record) {
            S.mode = Mode::Idle;
            Notification::create("Silicate: recording finished (" + std::to_string(S.macro.actions.size()) + " inputs)",
                                 NotificationIcon::Success)->show();
        } else if (S.mode == Mode::Play) {
            S.mode = Mode::Idle;
        }
    }

    void onQuit() {
        stopMacro();
        S.stepper = false;
        PlayLayer::onQuit();
    }
};

// ---- UI ---------------------------------------------------------------------------------------

class SilicateMacroPopup : public geode::Popup {
protected:
    TextInput* m_name = nullptr;
    CCLabelBMFont* m_status = nullptr;
    CCLabelBMFont* m_info = nullptr;
    CCMenuItemSpriteExtra* m_speedBtn = nullptr;
    CCMenuItemSpriteExtra* m_stepBtn = nullptr;

    CCMenuItemSpriteExtra* addButton(char const* text, SEL_MenuHandler cb, CCPoint pos, float width = 80.f) {
        auto b = CCMenuItemSpriteExtra::create(ButtonSprite::create(text, width, true, "bigFont.fnt", "GJ_button_01.png", 28.f, 0.5f), this, cb);
        b->setPosition(pos);
        m_buttonMenu->addChild(b);
        return b;
    }

    bool setup() {
        setTitle("Silicate Macro Bot");
        auto size = m_mainLayer->getContentSize();
        float cx = size.width / 2;

        m_name = TextInput::create(200.f, "Macro name");
        m_name->setString(S.name);
        m_name->setMaxCharCount(40);
        m_name->setPosition({cx, size.height - 52.f});
        m_mainLayer->addChild(m_name);

        m_info = CCLabelBMFont::create("", "chatFont.fnt");
        m_info->setScale(0.7f);
        m_info->setPosition({cx, size.height - 78.f});
        m_mainLayer->addChild(m_info);

        m_status = CCLabelBMFont::create("", "chatFont.fnt");
        m_status->setScale(0.7f);
        m_status->setOpacity(180);
        m_status->setPosition({cx, 18.f});
        m_mainLayer->addChild(m_status);

        float y1 = size.height - 108.f, y2 = y1 - 36.f, y3 = y2 - 36.f;
        addButton("Record", menu_selector(SilicateMacroPopup::onRecord), {cx - 90, y1});
        addButton("Play", menu_selector(SilicateMacroPopup::onPlay), {cx, y1});
        addButton("Stop", menu_selector(SilicateMacroPopup::onStop), {cx + 90, y1});
        addButton("Save", menu_selector(SilicateMacroPopup::onSave), {cx - 90, y2});
        addButton("Load", menu_selector(SilicateMacroPopup::onLoad), {cx, y2});
        addButton("Clear", menu_selector(SilicateMacroPopup::onClear), {cx + 90, y2});
        m_speedBtn = addButton("", menu_selector(SilicateMacroPopup::onSpeed), {cx - 60, y3}, 100.f);
        m_stepBtn = addButton("", menu_selector(SilicateMacroPopup::onStepper), {cx + 60, y3}, 100.f);
        refresh();
        return true;
    }

    void setBtnText(CCMenuItemSpriteExtra* b, std::string const& t) {
        if (auto spr = typeinfo_cast<ButtonSprite*>(b->getNormalImage())) spr->setString(t.c_str());
    }

    void refresh() {
        char const* mode = S.mode == Mode::Record ? "RECORDING" : S.mode == Mode::Play ? "PLAYING" : "idle";
        m_info->setString(fmt::format("{}  |  {} inputs  |  {} tps", mode, S.macro.actions.size(), S.macro.tps).c_str());
        setBtnText(m_speedBtn, fmt::format("Speed {:g}x", S.clock.speed));
        setBtnText(m_stepBtn, S.stepper ? "Stepper ON" : "Stepper off");
    }

    void say(std::string const& s) { m_status->setString(s.c_str()); refresh(); }

    void begin(Mode m) {
        S.mode = m;
        this->onClose(nullptr);
        restartLevel();
    }

    void onRecord(CCObject*) {
        if (!PlayLayer::get()) return say("Open a level first.");
        S.macro = silicate::Macro{};
        begin(Mode::Record);
    }
    void onPlay(CCObject*) {
        if (!PlayLayer::get()) return say("Open a level first.");
        if (S.macro.actions.empty()) return say("No macro loaded.");
        begin(Mode::Play);
    }
    void onStop(CCObject*) { stopMacro(); say("Stopped."); }
    void onClear(CCObject*) { stopMacro(); S.macro = silicate::Macro{}; say("Cleared."); }

    void onSpeed(CCObject*) {
        static const double presets[] = {1.0, 0.5, 0.25, 0.1};
        size_t i = 0;
        for (size_t k = 0; k < 4; ++k) if (presets[k] == S.clock.speed) i = k;
        S.clock.speed = presets[(i + 1) % 4];
        say("");
    }
    void onStepper(CCObject*) { S.stepper = !S.stepper; S.stepRequests = 0; say(""); }

    void onSave(CCObject*) {
        if (S.macro.actions.empty()) return say("Nothing to save.");
        S.name = safeName(m_name->getString());
        auto data = S.macro.serialize();
        auto path = macroDir() / (S.name + ".smac");
        auto res = geode::utils::file::writeBinary(path, geode::ByteVector(data.begin(), data.end()));
        say(res ? "Saved " + S.name : "Save failed.");
    }

    void onLoad(CCObject*) {
        S.name = safeName(m_name->getString());
        auto res = geode::utils::file::readBinary(macroDir() / (S.name + ".smac"));
        if (!res) return say("No macro named " + S.name);
        try {
            auto& v = res.unwrap();
            S.macro = silicate::Macro::deserialize(std::string(v.begin(), v.end()));
            say("Loaded " + S.name);
        } catch (std::exception const& e) {
            say(std::string("Load failed: ") + e.what());
        }
    }

public:
    static SilicateMacroPopup* create() {
        auto ret = new SilicateMacroPopup();
        if (ret->Popup::init(340.f, 230.f) && ret->setup()) {
            ret->autorelease();
            return ret;
        }
        delete ret;
        return nullptr;
    }
};

class $modify(SilicatePause, PauseLayer) {
    void customSetup() {
        PauseLayer::customSetup();
        auto menu = CCMenu::create();
        menu->setID("silicate-macro-menu"_spr);
        auto btn = CCMenuItemSpriteExtra::create(ButtonSprite::create("Macro"), this, menu_selector(SilicatePause::onSilicateMacro));
        menu->addChild(btn);
        auto win = CCDirector::get()->getWinSize();
        menu->setPosition({60.f, 30.f});
        this->addChild(menu);
    }

    void onSilicateMacro(CCObject*) {
        if (auto p = SilicateMacroPopup::create()) p->show();
    }
};
