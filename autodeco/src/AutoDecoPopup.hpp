#pragma once
#include <array>
#include <vector>

#include <Geode/Geode.hpp>
#include <Geode/ui/Popup.hpp>
#include <Geode/ui/TextInput.hpp>

#include "AIDecoClient.hpp"
#include "core/Style.hpp"

namespace autodeco {

class AutoDecoPopup : public geode::Popup {
public:
    static AutoDecoPopup* create();

protected:
    geode::TextInput* m_prompt = nullptr;
    cocos2d::CCLabelBMFont* m_styleLabel = nullptr;
    cocos2d::CCLabelBMFont* m_status = nullptr;
    std::array<cocos2d::CCLayerColor*, 11> m_swatches{};
    CCMenuItemSpriteExtra* m_generateBtn = nullptr;
    CCMenuItemSpriteExtra* m_forgetBtn = nullptr;
    std::vector<Style> m_styles;  // presets first, then learned styles
    int m_index = 0;
    AIDecoClient m_ai;
    // Retry state for the current prompt request
    struct Pending { std::string prompt, layoutJson; Style base; std::vector<std::string> chain; int attempt = 0; } m_pending;
    bool m_waiting = false;  // true while a retry is scheduled

    bool setup();
    void reloadStyles(std::string const& select = "");
    void select(int index);
    void showPalette(Palette const& p);
    void setStatus(std::string const& s);
    Style const& current() const { return m_styles[m_index]; }

    void onPrev(cocos2d::CCObject*);
    void onNext(cocos2d::CCObject*);
    void onGenerate(cocos2d::CCObject*);
    void onClear(cocos2d::CCObject*);
    void onStudy(cocos2d::CCObject*);
    void onForget(cocos2d::CCObject*);
    void runStyle(Style const& style);
    void sendAiRequest();
    void retryTick(float);
};

}  // namespace autodeco
