#include "DecoApplier.hpp"

#include <Geode/Geode.hpp>

#include <cstdio>

#include "LayoutScanner.hpp"
#include "core/DecoCatalog.hpp"

using namespace geode::prelude;

namespace autodeco {

constexpr int SPIKE_PROBE = 8, BLOCK_PROBE = 1;

namespace {
std::string num(double v) {
    char b[40];
    std::snprintf(b, sizeof b, "%.3f", v);
    std::string s = b;
    if (s.find('.') != std::string::npos) {
        while (s.back() == '0') s.pop_back();
        if (s.back() == '.') s.pop_back();
    }
    return s;
}
std::string i(int v) { return std::to_string(v); }

// Deletes objects through the editor's own "delete selected" path. A bare deleteObject() loop left the
// editor's selection list and trigger bookkeeping pointing at freed objects (heap corruption on the next delete).
void deleteThroughEditor(std::vector<GameObject*> const& objs) {
    auto* ui = EditorUI::get();
    if (!ui || objs.empty()) return;
    ui->deselectAll();
    auto* arr = CCArray::create();
    for (auto* o : objs) arr->addObject(o);
    ui->selectObjects(arr, true);
    ui->onDeleteSelected(nullptr);
    ui->deselectAll();
}

// Object keys (level save format): 1 id, 2 x, 3 y, 6 rotation, 21 main colour channel, 24 z layer,
// 25 z order, 32/128/129 scale, 57 groups, 103 high detail.
void writeObject(std::string& out, const Placement& p) {
    out += "1," + i(p.id) + ",2," + num(p.x) + ",3," + num(p.y);
    if (p.rotation != 0) out += ",6," + num(p.rotation);
    out += ",21," + i(p.channel) + ",24," + i(p.zLayer) + ",25," + i(p.zOrder);
    if (p.scale != 1) out += ",32," + num(p.scale) + ",128," + num(p.scale) + ",129," + num(p.scale);
    out += ",57," + i(DECO_GROUP) + ",103,1;";
}

// Colour trigger 899: 7/8/9 rgb, 10 fade time, 23 target channel, 35 opacity.
// Pulse trigger 1006: 7/8/9 rgb, 45 fade in, 46 hold, 47 fade out, 48 mode (0 = rgb), 51 target, 52 target type (0 = channel).
void writeTrigger(std::string& out, const TriggerPlacement& t) {
    if (t.type == TriggerPlacement::Color) {
        out += "1,899,2," + num(t.x) + ",3," + num(t.y) + ",7," + i(t.rgb[0]) + ",8," + i(t.rgb[1]) + ",9," + i(t.rgb[2]) +
               ",10," + num(t.duration) + ",23," + i(t.channel) + ",35,1,57," + i(DECO_GROUP) + ";";
    } else {
        out += "1,1006,2," + num(t.x) + ",3," + num(t.y) + ",7," + i(t.rgb[0]) + ",8," + i(t.rgb[1]) + ",9," + i(t.rgb[2]) +
               ",45," + num(t.duration) + ",46," + num(t.hold) + ",47," + num(t.fadeOut) + ",48,0,51," + i(t.channel) +
               ",52,0,57," + i(DECO_GROUP) + ";";
    }
}
}  // namespace

std::string DecoApplier::buildObjectString(const DecoPlan& plan) {
    std::string s;
    s.reserve(plan.objects.size() * 70 + plan.triggers.size() * 120);
    for (auto& t : plan.triggers) writeTrigger(s, t);
    for (auto& p : plan.objects) writeObject(s, p);
    return s;
}

DecoIds const& DecoApplier::decorationIds() {
    static DecoIds cache;
    static bool done = false;
    if (done) return cache;
    auto typeOf = [](int id, GameObjectType& t, bool& deco) {
        auto* o = GameObject::createWithKey(id);
        if (!o) return false;
        t = o->m_objectType;
        deco = o->m_isDecoration;
        return true;
    };
    GameObjectType spike{}, block{};
    bool d1 = false, d2 = false;
    bool sane = typeOf(SPIKE_PROBE, spike, d1) && typeOf(BLOCK_PROBE, block, d2) &&
                spike == GameObjectType::Hazard && block == GameObjectType::Solid;
    if (sane) {
        for (int id : allCatalogIds()) {
            GameObjectType t{};
            bool deco = false;
            if (!typeOf(id, t, deco)) continue;
            ++cache.checked;
            if (t == GameObjectType::Decoration || deco) cache.ids.insert(id);
        }
        cache.reliable = true;
    }
    done = sane;  // if the probe failed, try again next time
    return cache;
}

ApplyResult DecoApplier::apply(const DecoPlan& plan) {
    ApplyResult res;
    res.truncated = plan.truncated;
    auto* layer = LevelEditorLayer::get();
    auto* ui = EditorUI::get();
    if (!layer || !ui) { res.error = "The editor is not open."; return res; }
    if (plan.objects.empty() && plan.triggers.empty()) { res.error = "Nothing to generate."; return res; }

    std::string setup = buildObjectString(plan);
    auto* allObjects = layer->getAllObjects();
    res.levelBefore = allObjects ? (int)allObjects->count() : 0;
    auto* created = layer->createObjectsFromString(setup, true, true);
    if (!created) { res.error = "The editor refused the generated objects."; return res; }

    // Safety net: decoration must never have a hitbox. Anything the game classes as solid or a hazard is deleted.
    std::vector<GameObject*> bad;
    for (auto* obj : CCArrayExt<GameObject*>(created)) {
        if (!obj) continue;
        bool deco = obj->m_objectType == GameObjectType::Decoration || obj->m_isDecoration || obj->m_isTrigger;
        if (!deco) bad.push_back(obj); else ++res.created;
    }
    deleteThroughEditor(bad);
    res.rejected = (int)bad.size();
    allObjects = layer->getAllObjects();
    res.levelAfter = allObjects ? (int)allObjects->count() : 0;
    log::info("AutoDeco: planned {} objects + {} triggers, kept {}, rejected {}, editor objects {} -> {}",
              plan.objects.size(), plan.triggers.size(), res.created, res.rejected, res.levelBefore, res.levelAfter);
    return res;
}

int DecoApplier::clear() {
    auto* layer = LevelEditorLayer::get();
    auto* ui = EditorUI::get();
    if (!layer || !ui) return 0;
    std::vector<GameObject*> doomed;
    if (auto* all = layer->getAllObjects()) {
        for (auto* obj : CCArrayExt<GameObject*>(all)) {
            if (LayoutScanner::isGenerated(obj)) doomed.push_back(obj);
        }
    }
    // Sanity limit: AutoDeco caps itself at MAX_DECO_OBJECTS plus a few hundred triggers.
    if ((int)doomed.size() > MAX_DECO_OBJECTS + 1000) return -1;
    deleteThroughEditor(doomed);
    return (int)doomed.size();
}

}  // namespace autodeco
