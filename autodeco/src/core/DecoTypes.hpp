// Plain data types shared by the analyzer, generator and the Geode glue.
// Nothing here depends on Geode, so the whole decoration pipeline is natively testable.
#pragma once
#include <array>
#include <cstdint>
#include <string>
#include <unordered_set>
#include <vector>

namespace autodeco {

using RGB = std::array<int, 3>;

constexpr double CELL = 30.0;          // one block in editor units
constexpr int DECO_GROUP = 999;        // every generated object is tagged with this group
constexpr int MAX_DECO_OBJECTS = 6000; // hard cap so a huge level can't freeze the editor

// Colour channels. 1000-1009 are the game's special channels, 991-996 are AutoDeco's own custom channels.
namespace Ch {
constexpr int BG = 1000, G1 = 1001, LINE = 1002, OBJ = 1004, G2 = 1009;
constexpr int EDGE = 991, FILL = 992, ACCENT = 993, GLOW = 994, PILLAR = 995, BGDECO = 996;
}  // namespace Ch

// Z layers as stored in the level format (bottom to top).
namespace Z {
constexpr int B4 = -3, B3 = -1, B2 = 1, B1 = 3;
}

enum class Category { Solid, Hazard, Portal, Orb, Pad, Other };

// One editor object as seen by the scanner.
struct RawObject {
    int id = 0;
    double x = 0, y = 0;      // centre, editor units
    bool isSolid = false;     // collidable block (not slope/decoration)
    bool isHazard = false;    // the game flagged it as a hazard
    bool isDecoration = false;
    double scale = 1;         // uniform scale (learning only)
    double rotation = 0;      // degrees (learning only)
    int zLayer = 0;           // level-format z layer value (learning only)
};

struct Cell { int x = 0, y = 0; };

struct Rect {  // inclusive cell bounds
    int x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    int width() const { return x1 - x0 + 1; }
    int height() const { return y1 - y0 + 1; }
};

struct Platform {
    Rect r;
    int component = 0;
    bool grounded = false;   // touches the ground row
    bool supported = false;  // grounded, or another solid cell directly below
};

struct Component {  // a contiguous solid region
    Rect bbox;
    int cells = 0;
};

struct Marker {  // hazard / portal / orb / pad
    int id = 0;
    int cx = 0, cy = 0;  // cell
    double x = 0, y = 0; // world centre
};

struct Layout {
    std::vector<Platform> platforms;
    std::vector<Component> components;
    std::vector<Marker> hazards, portals, orbs, pads;
    std::unordered_set<long long> solid;  // see cellKey
    Rect bounds;
    int objectCount = 0;
    bool empty() const { return objectCount == 0; }
    bool isSolid(int cx, int cy) const;
};

inline long long cellKey(int cx, int cy) { return (long long)(((unsigned long long)(unsigned int)cx << 32) | (unsigned int)cy); }
inline int keyX(long long k) { return (int)(unsigned int)((unsigned long long)k >> 32); }
inline int keyY(long long k) { return (int)(unsigned int)((unsigned long long)k & 0xFFFFFFFFull); }
inline bool Layout::isSolid(int cx, int cy) const { return solid.count(cellKey(cx, cy)) != 0; }

// What the generator emits.
struct Placement {
    int id = 0;
    double x = 0, y = 0;
    double scale = 1;
    double rotation = 0;
    int channel = Ch::ACCENT;
    int zLayer = Z::B3;
    int zOrder = 0;
};

struct TriggerPlacement {
    enum Type { Color, Pulse } type = Color;
    double x = 0, y = 0;
    int channel = 0;
    RGB rgb{{255, 255, 255}};
    double duration = 0;  // colour trigger fade; pulse fade-in
    double hold = 0, fadeOut = 0;
};

struct ChannelColor {
    int channel = 0;
    RGB rgb{{0, 0, 0}};
};

struct DecoPlan {
    std::vector<Placement> objects;
    std::vector<TriggerPlacement> triggers;
    std::vector<ChannelColor> colors;  // channel defaults (also emitted as start triggers)
    bool truncated = false;
    int skippedRules = 0;  // rules dropped because the game treats all their objects as solid/hazards
};

}  // namespace autodeco
