#include "AutoDecoPopup.hpp"

#include <cctype>
#include <chrono>

#include "DecoApplier.hpp"
#include "LayoutScanner.hpp"
#include "StyleStore.hpp"
#include "core/AIProtocol.hpp"
#include "core/DecoGenerator.hpp"
#include "core/LayoutAnalyzer.hpp"
#include "core/StyleLearner.hpp"

using namespace geode::prelude;

namespace autodeco {

AutoDecoPopup* AutoDecoPopup::create() {
    auto* ret = new AutoDecoPopup();
    if (ret->Popup::init(380.f, 300.f) && ret->setup()) {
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
    float top = size.height;

    // Style selector: < Neon >  (presets, then styles AutoDeco has learned)
    auto leftSpr = CCSprite::createWithSpriteFrameName("GJ_arrow_03_001.png");
    auto rightSpr = CCSprite::createWithSpriteFrameName("GJ_arrow_03_001.png");
    rightSpr->setFlipX(true);
    auto left = CCMenuItemSpriteExtra::create(leftSpr, this, menu_selector(AutoDecoPopup::onPrev));
    auto right = CCMenuItemSpriteExtra::create(rightSpr, this, menu_selector(AutoDecoPopup::onNext));
    left->setPosition({cx - 100.f, top - 52.f});
    right->setPosition({cx + 100.f, top - 52.f});
    m_buttonMenu->addChild(left);
    m_buttonMenu->addChild(right);

    m_styleLabel = CCLabelBMFont::create("", "goldFont.fnt");
    m_styleLabel->setPosition({cx, top - 52.f});
    m_mainLayer->addChild(m_styleLabel);

    // Colour preview swatches
    float sw = 20.f, gap = 6.f;
    float startX = cx - (11 * sw + 10 * gap) / 2 + sw / 2;
    for (size_t i = 0; i < m_swatches.size(); ++i) {
        auto* c = CCLayerColor::create({0, 0, 0, 255}, sw, sw);
        c->ignoreAnchorPointForPosition(false);
        c->setAnchorPoint({0.5f, 0.5f});
        c->setPosition({startX + i * (sw + gap), top - 88.f});
        m_mainLayer->addChild(c);
        m_swatches[i] = c;
    }
    auto sub = CCLabelBMFont::create("bg  ground  g2  line  obj  edge  fill  accent  glow  pillar  bg-deco", "chatFont.fnt");
    sub->setScale(0.42f);
    sub->setOpacity(150);
    sub->setPosition({cx, top - 106.f});
    m_mainLayer->addChild(sub);

    // Prompt
    m_prompt = TextInput::create(330.f, "Describe a look (optional) - empty = use the selected style");
    m_prompt->setMaxCharCount(200);
    m_prompt->setPosition({cx, top - 140.f});
    m_mainLayer->addChild(m_prompt);

    // Wrapped, centred, readable: results and reasons are shown here, so it must never shrink to nothing.
    m_status = CCLabelBMFont::create("", "chatFont.fnt", 560.f, kCCTextAlignmentCenter);
    m_status->setScale(0.6f);
    m_status->setPosition({cx, 104.f});
    m_mainLayer->addChild(m_status);

    // Row 1: teach it
    auto study = CCMenuItemSpriteExtra::create(ButtonSprite::create("Study Level"), this, menu_selector(AutoDecoPopup::onStudy));
    study->setPosition({cx - 70.f, 66.f});
    m_buttonMenu->addChild(study);
    m_forgetBtn = CCMenuItemSpriteExtra::create(ButtonSprite::create("Forget"), this, menu_selector(AutoDecoPopup::onForget));
    m_forgetBtn->setPosition({cx + 95.f, 66.f});
    m_buttonMenu->addChild(m_forgetBtn);

    // Row 2: use it
    m_generateBtn = CCMenuItemSpriteExtra::create(ButtonSprite::create("Generate Deco"), this, menu_selector(AutoDecoPopup::onGenerate));
    m_generateBtn->setPosition({cx - 75.f, 28.f});
    m_buttonMenu->addChild(m_generateBtn);
    auto clear = CCMenuItemSpriteExtra::create(ButtonSprite::create("Clear Deco"), this, menu_selector(AutoDecoPopup::onClear));
    clear->setPosition({cx + 90.f, 28.f});
    m_buttonMenu->addChild(clear);

    reloadStyles();
    return true;
}

void AutoDecoPopup::reloadStyles(std::string const& select) {
    m_styles.clear();
    for (auto& n : Styles::presetNames()) m_styles.push_back(Styles::preset(n));
    for (auto& s : StyleStore::loadAll()) m_styles.push_back(s);
    int idx = 0;
    if (!select.empty()) {
        for (size_t i = 0; i < m_styles.size(); ++i) if (m_styles[i].name == select) idx = (int)i;
    }
    this->select(idx);
}

void AutoDecoPopup::select(int index) {
    int n = (int)m_styles.size();
    m_index = ((index % n) + n) % n;
    Style const& s = current();
    std::string label = s.name;
    if (!s.learned) label[0] = (char)std::toupper((unsigned char)label[0]);
    else label += " (learned)";
    m_styleLabel->setString(label.c_str());
    m_styleLabel->limitLabelWidth(170.f, 0.7f, 0.3f);
    m_forgetBtn->setVisible(s.learned);
    m_forgetBtn->setEnabled(s.learned);
    showPalette(s.palette);
}

void AutoDecoPopup::showPalette(Palette const& p) {
    RGB const* all[11] = {&p.bg, &p.ground, &p.ground2, &p.line, &p.obj, &p.edge, &p.fill, &p.accent, &p.glow, &p.pillar, &p.bgdeco};
    for (size_t i = 0; i < m_swatches.size(); ++i) {
        m_swatches[i]->setColor({(GLubyte)(*all[i])[0], (GLubyte)(*all[i])[1], (GLubyte)(*all[i])[2]});
    }
}

void AutoDecoPopup::onPrev(CCObject*) { select(m_index - 1); }
void AutoDecoPopup::onNext(CCObject*) { select(m_index + 1); }

void AutoDecoPopup::setStatus(std::string const& s) { m_status->setString(s.c_str()); }

void AutoDecoPopup::onClear(CCObject*) {
    int n = DecoApplier::clear();
    if (n < 0) return setStatus("Refused: far more objects matched than AutoDeco could have made. Nothing was deleted.");
    setStatus(n ? "Removed " + std::to_string(n) + " generated objects. (Undo brings them back.)" : "No generated objects to remove.");
}

void AutoDecoPopup::onForget(CCObject*) {
    if (!current().learned) return;
    std::string name = current().name;
    bool ok = StyleStore::remove(name);
    reloadStyles();
    setStatus(ok ? "Forgot '" + name + "'." : "Could not delete '" + name + "'.");
}

// Study the open level: learn how its existing decoration relates to its gameplay.
void AutoDecoPopup::onStudy(CCObject*) {
    auto* layer = LevelEditorLayer::get();
    if (!layer) return setStatus("Open a level in the editor first.");
    auto raw = LayoutScanner::scan();  // excludes anything AutoDeco generated itself
    Style const& base = current();

    std::string levelName = layer->m_level ? std::string(layer->m_level->m_levelName) : std::string();
    std::string name = base.learned ? base.name : StyleStore::uniqueName(levelName.empty() ? "learned" : levelName, {});
    auto res = StyleLearner::learn(raw, base.palette, name);
    if (!res.ok()) return setStatus(res.summary + "\n" + LayoutAnalyzer::describeScan(raw));

    Style result = res.style;
    bool merged = false;
    if (base.learned) {  // studying while a learned style is selected teaches that style more
        result = StyleLearner::merge(base, res.style);
        merged = true;
    }
    if (!StyleStore::save(result)) return setStatus("Learned it, but could not save the style to disk.");
    reloadStyles(result.name);
    setStatus(res.summary + (merged ? " Added to '" : " Saved as '") + result.name + "'.");
}

void AutoDecoPopup::onGenerate(CCObject*) {
    if (m_ai.busy() || m_waiting) return;
    if (!LevelEditorLayer::get()) return setStatus("Open a level in the editor first.");

    std::string prompt = m_prompt->getString();
    Style base = current();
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
    m_ai.request(m_pending.prompt, m_pending.layoutJson, m_pending.base, m_styles, model,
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
        showPalette(style.palette);
        runStyle(style);
    });
}

void AutoDecoPopup::runStyle(Style const& style) {
    // Regenerating replaces the previous run instead of stacking on top of it.
    if (DecoApplier::clear() < 0) return setStatus("Refused to clear: too many objects matched. Nothing was deleted.");
    auto raw = LayoutScanner::scan();
    auto layout = LayoutAnalyzer::analyze(raw);
    if (layout.empty()) return setStatus("The level has no objects to decorate yet.");
    if (layout.solid.empty() && layout.hazards.empty() && layout.portals.empty())
        return setStatus("Nothing to decorate around: no solid blocks, hazards or portals found.\n" + LayoutAnalyzer::describeScan(raw));
    uint64_t seed = (uint64_t)std::chrono::steady_clock::now().time_since_epoch().count();
    auto const& deco = DecoApplier::decorationIds();
    auto plan = DecoGenerator::generate(layout, style, seed, deco.reliable ? &deco.ids : nullptr);
    if (plan.objects.empty()) {
        std::string why = plan.skippedRules ? "the game treats all the objects this style needs as solid/hazards (" +
                                                 std::to_string(plan.skippedRules) + " rules skipped)"
                                            : "its rules matched no spots in this layout";
        return setStatus("'" + style.name + "' produced nothing: " + why + ". Try another style.\n" + LayoutAnalyzer::describeScan(raw));
    }
    auto res = DecoApplier::apply(plan);
    if (!res.error.empty()) return setStatus(res.error);
    // An unmissable report, so a "nothing happened" can always be explained.
    {
        std::string report = "Style: " + style.name + "\n" +
            LayoutAnalyzer::describeScan(raw) + "\n" +
            "Layout: " + std::to_string(layout.platforms.size()) + " platforms, " + std::to_string(layout.hazards.size()) + " hazards, " +
            std::to_string(layout.portals.size() + layout.orbs.size() + layout.pads.size()) + " portals/orbs/pads.\n" +
            "Planned: " + std::to_string(plan.objects.size()) + " objects + " + std::to_string(plan.triggers.size()) + " triggers" +
            (plan.skippedRules ? " (" + std::to_string(plan.skippedRules) + " rules skipped: solid objects)" : "") + ".\n" +
            "Type check: " + (deco.reliable ? std::to_string(deco.ids.size()) + " of " + std::to_string(deco.checked) + " catalogue objects confirmed as decoration" : std::string("unavailable (not filtered)")) + ".\n" +
            "Kept by the editor: " + std::to_string(res.created) + ", removed as solid: " + std::to_string(res.rejected) + ".\n" +
            "Level objects: " + std::to_string(res.levelBefore) + " -> " + std::to_string(res.levelAfter) + ".";
        FLAlertLayer::create("AutoDeco report", report, "OK")->show();
    }
    std::string msg = "'" + style.name + "': " + std::to_string(res.created) + " objects in group " + std::to_string(DECO_GROUP) + ".";
    if (res.truncated) msg += " (capped)";
    if (plan.skippedRules) msg += " Skipped " + std::to_string(plan.skippedRules) + " rules that needed solid objects.";
    if (res.rejected) msg += " " + std::to_string(res.rejected) + " solid objects removed.";
    setStatus(msg);
}

}  // namespace autodeco
