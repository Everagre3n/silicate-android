#include "LayoutScanner.hpp"

#include <Geode/Geode.hpp>

using namespace geode::prelude;

namespace autodeco {

bool LayoutScanner::isGenerated(GameObject* obj) {
    if (!obj || !obj->m_groups) return false;
    int n = obj->m_groupCount;
    if (n <= 0 || n > (int)obj->m_groups->size()) return false;  // implausible data: never treat as ours
    bool inGroup = false;
    for (int i = 0; i < n; ++i) {
        if ((*obj->m_groups)[i] == DECO_GROUP) { inGroup = true; break; }
    }
    if (!inGroup) return false;
    // Blast-radius limit: only decoration, No Touch objects and triggers can ever count as AutoDeco's. A block or hazard
    // with a hitbox is never "generated", whatever groups it is in, so Clear Deco cannot delete gameplay.
    return obj->m_objectType == GameObjectType::Decoration || obj->m_isDecoration || obj->m_isTrigger || obj->m_isNoTouch;
}

std::vector<RawObject> LayoutScanner::scan() {
    std::vector<RawObject> out;
    auto* layer = LevelEditorLayer::get();
    if (!layer) return out;
    auto* all = layer->getAllObjects();
    if (!all) return out;
    for (auto* obj : CCArrayExt<GameObject*>(all)) {
        if (!obj || isGenerated(obj)) continue;
        RawObject r;
        r.id = obj->m_objectID;
        auto p = obj->getPosition();
        r.x = p.x;
        r.y = p.y;
        // "No touch" objects have no hitbox, so they are decoration whatever their type (a lot of creators build
        // their detail out of regular blocks with No Touch on).
        bool noTouch = obj->m_isNoTouch;
        r.isSolid = obj->m_objectType == GameObjectType::Solid && !noTouch;
        r.isHazard = obj->m_objectType == GameObjectType::Hazard && !noTouch;
        r.isDecoration = obj->m_objectType == GameObjectType::Decoration || obj->m_isDecoration || noTouch;
        r.scale = obj->m_scaleX;
        r.rotation = obj->getRotation();
        r.zLayer = (int)obj->m_zLayer;
        out.push_back(r);
    }
    return out;
}

}  // namespace autodeco
