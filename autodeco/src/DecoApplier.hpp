// Spawns a DecoPlan into the open editor level and removes it again.
// Every generated object (including triggers) is put in group 999, so "Clear" can find them.
#pragma once
#include <string>

#include "core/DecoTypes.hpp"

namespace autodeco {

struct ApplyResult {
    int created = 0;       // objects + triggers that now exist in the editor
    int rejected = 0;      // spawned objects the game reported as solid/hazard; deleted again
    bool truncated = false;
    int levelBefore = 0, levelAfter = 0;  // editor object count around the spawn (proof it reached the level)
    std::string error;     // non-empty on failure
};

class DecoApplier {
public:
    // Level-string text for a plan (exposed for tests and debugging).
    static std::string buildObjectString(const DecoPlan& plan);
    static ApplyResult apply(const DecoPlan& plan);
    // Deletes AutoDeco's own objects (decoration/triggers in group 999). Returns how many were removed, or -1 if it
    // refused because far more objects matched than AutoDeco could ever have made (nothing is deleted then).
    static int clear();
};

}  // namespace autodeco
