// Turns the editor's object list into a structural description of the level:
// solid platforms (merged into rectangles), contiguous regions, hazards, portals, orbs and pads.
#pragma once
#include <string>
#include <vector>

#include "DecoTypes.hpp"

namespace autodeco {

class LayoutAnalyzer {
public:
    static Category classify(const RawObject& o);
    static Layout analyze(const std::vector<RawObject>& objects);

    // One-line plain-language report of what a scan found, for the UI ("Scanned 120 objects: 80 solid ...").
    static std::string describeScan(const std::vector<RawObject>& objects);

    // Compact JSON description of the layout for the LLM (capped so the prompt stays small).
    static std::string summaryJson(const Layout& layout, size_t maxItems = 160);
};

}  // namespace autodeco
