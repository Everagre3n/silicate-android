// Geode side of the analyzer: reads the open editor level into RawObjects.
#pragma once
#include <vector>

#include "core/DecoTypes.hpp"

class GameObject;

namespace autodeco {

class LayoutScanner {
public:
    // All objects in the open editor level except ones AutoDeco generated (group 999).
    static std::vector<RawObject> scan();
    // True if the object carries AutoDeco's group.
    static bool isGenerated(GameObject* obj);
};

}  // namespace autodeco
