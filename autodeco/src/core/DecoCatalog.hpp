// Decoration object catalogue. Every ID and size below was read from the Geometry Dash 2.2091 APK
// (the object table in libcocos2dcpp.so and the GJ_GameSheet*.plist frame sizes), not guessed.
// Sizes are in editor units (a block is 30x30). All of these are "d_*"/light/outline decoration frames.
#pragma once
#include <string>
#include <vector>

namespace autodeco {

struct DecoVariant {
    int id;
    float w, h;
};

// Returns the variants for a kind, or nullptr when the kind is unknown.
const std::vector<DecoVariant>* decoVariants(const std::string& kind);
bool isKnownKind(const std::string& kind);
const std::vector<std::string>& allKinds();
std::vector<int> allCatalogIds();  // every ID in the catalogue (to ask the game which ones are really decoration)

// IDs used when classifying what the user already built (also from the APK object table).
bool isHazardId(int id);
bool isPortalId(int id);
bool isOrbId(int id);
bool isPadId(int id);

}  // namespace autodeco
