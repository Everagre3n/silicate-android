#pragma once
#include <array>
#include <optional>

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
    int m_presetIndex = 0;
    std::optional<Style> m_aiStyle;  // last style returned by the model (shown in the swatches until a preset is picked)
    AIDecoClient m_ai;
    // Retry state for the current prompt request
    struct Pending { std::string prompt, layoutJson; Style base; std::vector<std::string> chain; int attempt = 0; } m_pending;
    bool m_waiting = false;  // true while a retry is scheduled

    bool setup();
    void onPrev(cocos2d::CCObject*);
    void onNext(cocos2d::CCObject*);
    void onGenerate(cocos2d::CCObject*);
    void onClear(cocos2d::CCObject*);
    void selectPreset(int index);
    void showPalette(Palette const& p);
    void setStatus(std::string const& s);
    void runStyle(Style const& style);
    void sendAiRequest();
    void retryTick(float);
};

}  // namespace autodeco
