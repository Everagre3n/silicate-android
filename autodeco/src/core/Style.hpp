// A Style is pure data: a colour palette plus a list of placement rules.
// The three built-in presets and any style returned by the AI go through the same generator.
#pragma once
#include <string>
#include <vector>

#include "DecoTypes.hpp"
#include "Json.hpp"

namespace autodeco {

struct Palette {
    RGB bg, ground, ground2, line, obj;           // the game's own channels
    RGB edge, fill, accent, glow, pillar, bgdeco; // AutoDeco's custom channels
};

// where: edge | interior | pillar | hazard | portal | orb | pad | interactive | background | ground
// color / layer use the slot names listed in slotChannel() / layerZ().
struct Rule {
    std::string kind = "square";
    std::string where = "edge";
    std::string side = "all";    // edge only: all | top | bottom | left | right
    std::string color = "accent";
    std::string layer = "mid";   // back | mid | front | top
    int every = 1;               // spacing in cells
    double scale = 1.0;          // longest side of the object, in cells
    double chance = 1.0;         // 0..1
    double jitter = 0.0;         // random offset in cells
    double rotation = 0.0;       // degrees
    int rowMin = 2, rowMax = 12; // background: rows above the ground
    int variant = -1;            // -1 = random variant
    // Learned rules (objectId > 0): place exactly this object at an absolute scale, offset from its anchor.
    int objectId = 0;
    double dx = 0, dy = 0;       // offset from the anchor (cell centre / marker), in cells
    int support = 0, eligible = 0;  // how many examples / how many eligible spots they came from (for merging)
};

struct Style {
    std::string name = "custom";
    Palette palette{};
    std::vector<Rule> rules;
    bool pulses = false;
    int bpm = 128;
    bool recolorLevel = true;    // false: only AutoDeco's own channels are set, never BG/ground/line/OBJ
    bool learned = false;        // produced by StyleLearner (shown separately in the UI)
};

namespace Styles {
const std::vector<std::string>& presetNames();  // neon, minimal, tech
Style preset(const std::string& name);           // unknown names fall back to neon
}  // namespace Styles

int slotChannel(const std::string& slot, bool* ok = nullptr);
int layerZ(const std::string& layer, bool* ok = nullptr);
const std::vector<std::string>& whereValues();

double contrastRatio(const RGB& a, const RGB& b);  // WCAG contrast, 1..21
// Shifts `c` towards white or black until it reaches `minRatio` against `bg`.
RGB ensureContrast(RGB c, const RGB& bg, double minRatio);

bool parseColor(const json::Value& v, RGB& out);   // "#RRGGBB", "RRGGBB" or [r,g,b]
std::string toHex(const RGB& c);

// Persistence for learned styles (full fidelity, including learned rule fields).
json::Value styleToJson(const Style& s);
Style styleFromStoredJson(const json::Value& j);  // throws std::runtime_error on unusable input

// Builds a style from AI JSON on top of `base`. Throws std::runtime_error on unusable input.
// Unknown kinds / enum values are dropped, numbers clamped, rule count capped.
// `library` (optional) lets "base" name a learned style as well as a preset.
Style styleFromJson(const json::Value& j, const Style& base, const std::vector<Style>* library = nullptr);

}  // namespace autodeco
