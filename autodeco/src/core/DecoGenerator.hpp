// Executes a Style's rules against an analysed Layout and returns what to spawn.
// Everything it makes is a hitbox-free "d_*"/light/outline object (see DecoCatalog.hpp).
#pragma once
#include <cstdint>
#include <unordered_set>

#include "DecoTypes.hpp"
#include "Style.hpp"

namespace autodeco {

class DecoGenerator {
public:
    // `allowed` (optional): catalogue object IDs the game confirmed are decoration; others are never used.
    static DecoPlan generate(const Layout& layout, const Style& style, uint64_t seed,
                             const std::unordered_set<int>* allowed = nullptr);
    static DecoPlan generatePreset(const Layout& layout, const std::string& preset, uint64_t seed);
};

}  // namespace autodeco
