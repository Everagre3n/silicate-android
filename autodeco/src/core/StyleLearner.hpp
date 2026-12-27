// "Studies" a decorated level and turns what it finds into a reusable Style.
//
// This is example-based learning, not a neural network: it classifies every decoration object by how it
// relates to the level's structure (edge of a block, block interior, support pillar, hazard/portal halo,
// background), groups identical uses together, and measures how often and how they are used (object,
// scale, rotation, layer, offset, density, spacing). More studied levels -> better statistics (merge()).
#pragma once
#include <string>
#include <vector>

#include "DecoTypes.hpp"
#include "Style.hpp"

namespace autodeco {

struct LearnResult {
    Style style;
    int decorations = 0;  // decoration objects studied
    int rules = 0;        // distinct usage patterns kept
    std::string summary;  // human-readable report for the UI
    bool ok() const { return rules > 0; }
};

class StyleLearner {
public:
    static constexpr int MIN_DECORATIONS = 12;

    // `objects` must contain the whole level (gameplay + decoration, decoration flagged with isDecoration).
    // `palette` is stored in the learned style (colours themselves are chosen by the user's palette/preset).
    static LearnResult learn(const std::vector<RawObject>& objects, const Palette& palette, const std::string& name);

    // Combines two learned styles: matching rules pool their examples (chance = total used / total eligible).
    static Style merge(const Style& a, const Style& b);
};

}  // namespace autodeco
