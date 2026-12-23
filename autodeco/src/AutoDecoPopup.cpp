#include "AutoDecoPopup.hpp"

#include <cctype>
#include <chrono>

#include "DecoApplier.hpp"
#include "LayoutScanner.hpp"
#include "core/AIProtocol.hpp"
#include "core/DecoGenerator.hpp"
#include "core/LayoutAnalyzer.hpp"

using namespace geode::prelude;

namespace autodeco {

AutoDecoPopup* AutoDecoPopup::create() {
    auto* ret = new AutoDecoPopup();
    if (ret->Popup::init(370.f, 250.f) && ret->setup()) {
        ret->autorelease();
        return ret;
    }
    delete ret;
    return nullptr;
}

bool AutoDecoPopup::setup() {
    setTitle("AutoDeco");
    auto size = m_mainLayer->getContentSize();
    float cx = size.width / 2;

    // Preset selector: < Neon >
    auto leftSpr = CCSprite::createWithSpriteFrameName("GJ_arrow_03_001.png");
    auto rightSpr = CCSprite::createWithSpriteFrameName("GJ_arrow_03_001.png");
    rightSpr->setFlipX(true);
    auto left = CCMenuItemSpriteExtra::create(leftSpr, this, menu_selector(AutoDecoPopup::onPrev));
    auto right = CCMenuItemSpriteExtra::create(rightSpr, this, menu_selector(AutoDecoPopup::onNext));
    left->setPosition({cx - 80.f, size.height - 52.f});
    right->setPosition({cx + 80.f, size.height - 52.f});
    m_buttonMenu->addChild(left);
    m_buttonMenu->addChild(right);

    m_styleLabel = CCLabelBMFont::create("", "goldFont.fnt");
    m_styleLabel->setScale(0.7f);
    m_styleLabel->setPosition({cx, size.height - 52.f});
    m_mainLayer->addChild(m_styleLabel);

    // Colour preview swatches
    float sw = 20.f, gap = 6.f;
    float startX = cx - (11 * sw + 10 * gap) / 2 + sw / 2;
    for (size_t i = 0; i < m_swatches.size(); ++i) {
        auto* c = CCLayerColor::create({0, 0, 0, 255}, sw, sw);
        c->ignoreAnchorPointForPosition(false);
        c->setAnchorPoint({0.5f, 0.5f});
        c->setPosition({startX + i * (sw + gap), size.height - 88.f});
        m_mainLayer->addChild(c);
        m_swatches[i] = c;
    }
    auto sub = CCLabelBMFont::create("bg  ground  g2  line  obj  edge  fill  accent  glow  pillar  bg-deco", "chatFont.fnt");
    sub->setScale(0.42f);
    sub->setOpacity(150);
    sub->setPosition({cx, size.height - 106.f});
    m_mainLayer->addChild(sub);

    // Prompt
    m_prompt = TextInput::create(320.f, "Describe a look (optional) - leave empty to use the preset");
    m_prompt->setMaxCharCount(200);
    m_prompt->setPosition({cx, size.height - 140.f});
    m_mainLayer->addChild(m_prompt);

    m_status = CCLabelBMFont::create("", "chatFont.fnt");
    m_status->setScale(0.6f);
    m_status->setPosition({cx, 62.f});
    m_mainLayer->addChild(m_status);

    m_generateBtn = CCMenuItemSpriteExtra::create(ButtonSprite::create("Generate Deco"), this, menu_selector(AutoDecoPopup::onGenerate));
    m_generateBtn->setPosition({cx - 70.f, 28.f});
    m_buttonMenu->addChild(m_generateBtn);
    auto clear = CCMenuItemSpriteExtra::create(ButtonSprite::create("Clear Deco"), this, menu_selector(AutoDecoPopup::onClear));
    clear->setPosition({cx + 85.f, 28.f});
    m_buttonMenu->addChild(clear);

    selectPreset(0);
    return true;
}

void AutoDecoPopup::selectPreset(int index) {
    auto const& names = Styles::presetNames();
    int n = (int)names.size();
    m_presetIndex = ((index % n) + n) % n;
    m_aiStyle.reset();
    std::string name = names[m_presetIndex];
    name[0] = (char)std::toupper((unsigned char)name[0]);
    m_styleLabel->setString(name.c_str());
    showPalette(Styles::preset(names[m_presetIndex]).palette);
}

void AutoDecoPopup::showPalette(Palette const& p) {
    RGB const* all[11] = {&p.bg, &p.ground, &p.ground2, &p.line, &p.obj, &p.edge, &p.fill, &p.accent, &p.glow, &p.pillar, &p.bgdeco};
    for (size_t i = 0; i < m_swatches.size(); ++i) {
        m_swatches[i]->setColor({(GLubyte)(*all[i])[0], (GLubyte)(*all[i])[1], (GLubyte)(*all[i])[2]});
    }
}

void AutoDecoPopup::onPrev(CCObject*) { selectPreset(m_presetIndex - 1); }
void AutoDecoPopup::onNext(CCObject*) { selectPreset(m_presetIndex + 1); }

void AutoDecoPopup::setStatus(std::string const& s) { m_status->setString(s.c_str()); }

void AutoDecoPopup::onClear(CCObject*) {
    int n = DecoApplier::clear();
    setStatus(n ? "Removed " + std::to_string(n) + " generated objects." : "No generated objects to remove.");
}

void AutoDecoPopup::onGenerate(CCObject*) {
    if (m_ai.busy() || m_waiting) return;
    if (!LevelEditorLayer::get()) return setStatus("Open a level in the editor first.");

    std::string prompt = m_prompt->getString();
    Style base = Styles::preset(Styles::presetNames()[m_presetIndex]);
    if (prompt.empty()) return runStyle(base);

    auto layout = LayoutAnalyzer::analyze(LayoutScanner::scan());
    if (layout.empty()) return setStatus("The level has no objects to decorate yet.");
    auto* mod = Mod::get();
    m_pending = {prompt, LayoutAnalyzer::summaryJson(layout), base,
                 AIProtocol::modelChain(mod->getSettingValue<std::string>("model"), mod->getSettingValue<bool>("fallback-models")), 0};
    m_generateBtn->setEnabled(false);
    sendAiRequest();
}

void AutoDecoPopup::retryTick(float) {
    m_waiting = false;
    sendAiRequest();
}

void AutoDecoPopup::sendAiRequest() {
    std::string const& model = AIProtocol::modelForAttempt(m_pending.chain, m_pending.attempt);
    setStatus(m_pending.attempt ? "Asking " + model + " (try " + std::to_string(m_pending.attempt + 1) + "/" +
                                      std::to_string(AIProtocol::maxAttempts(m_pending.chain)) + ")..."
                                : "Asking " + model + " for a style...");
    m_ai.request(m_pending.prompt, m_pending.layoutJson, m_pending.base, model,
                 [this](bool ok, Style style, std::string error, int httpCode) {
        if (!ok && AIProtocol::isRetryable(httpCode) && m_pending.attempt + 1 < AIProtocol::maxAttempts(m_pending.chain)) {
            int wait = AIProtocol::retryDelaySeconds(m_pending.attempt);
            ++m_pending.attempt;
            setStatus((httpCode > 0 ? "The model is busy (HTTP " + std::to_string(httpCode) + ")" : std::string("Connection problem")) +
                      ". Retrying with " + AIProtocol::modelForAttempt(m_pending.chain, m_pending.attempt) + " in " +
                      std::to_string(wait) + "s (" + std::to_string(m_pending.attempt + 1) + "/" +
                      std::to_string(AIProtocol::maxAttempts(m_pending.chain)) + ")...");
            m_waiting = true;
            this->scheduleOnce(schedule_selector(AutoDecoPopup::retryTick), (float)wait);
            return;
        }
        m_generateBtn->setEnabled(true);
        if (!ok) return setStatus(error);
        m_aiStyle = style;
        showPalette(style.palette);
        runStyle(style);
    });
}

void AutoDecoPopup::runStyle(Style const& style) {
    // Regenerating replaces the previous run instead of stacking on top of it.
    DecoApplier::clear();
    auto layout = LayoutAnalyzer::analyze(LayoutScanner::scan());
    if (layout.empty()) return setStatus("The level has no objects to decorate yet.");
    uint64_t seed = (uint64_t)std::chrono::steady_clock::now().time_since_epoch().count();
    auto plan = DecoGenerator::generate(layout, style, seed);
    auto res = DecoApplier::apply(plan);
    if (!res.error.empty()) return setStatus(res.error);
    std::string msg = "'" + style.name + "': " + std::to_string(res.created) + " objects in group " + std::to_string(DECO_GROUP) + ".";
    if (res.truncated) msg += " (capped)";
    if (res.rejected) msg += " " + std::to_string(res.rejected) + " solid objects removed.";
    setStatus(msg);
}

}  // namespace autodeco
