#include "Style.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cctype>
#include <cstdlib>
#include <stdexcept>

#include "DecoCatalog.hpp"

namespace autodeco {

namespace {
Rule R(const char* kind, const char* where, const char* color, const char* layer, double scale = 1.0,
       int every = 1, double chance = 1.0, const char* side = "all") {
    Rule r;
    r.kind = kind; r.where = where; r.color = color; r.layer = layer;
    r.scale = scale; r.every = every; r.chance = chance; r.side = side;
    return r;
}
Rule Bg(const char* kind, const char* color, double scale, int every, int rowMin, int rowMax, double jitter = 2.0,
        const char* layer = "back") {
    Rule r = R(kind, "background", color, layer, scale, every);
    r.rowMin = rowMin; r.rowMax = rowMax; r.jitter = jitter;
    return r;
}

Style neon() {
    Style s;
    s.name = "neon";
    s.palette = {{{6, 6, 22}}, {{12, 10, 40}}, {{16, 14, 54}}, {{0, 255, 230}}, {{20, 20, 56}},
                 {{0, 255, 240}}, {{14, 14, 46}}, {{255, 0, 200}}, {{0, 190, 255}}, {{70, 0, 150}}, {{40, 10, 110}}};
    s.pulses = true;
    s.bpm = 128;
    s.rules = {
        R("glow_square", "edge", "glow", "back", 1.35, 1, 0.9, "all"),   // soft halo around every exposed block
        R("outline", "edge", "edge", "front", 1.0, 1, 1.0, "all"),       // bright outline
        R("cap", "edge", "accent", "front", 1.0, 1, 1.0, "top"),         // magenta top strip
        R("outline", "interior", "pillar", "back", 1.0, 1, 0.55),        // faint interior grid
        R("slim", "pillar", "glow", "mid", 1.0, 4),                      // glowing support rails
        R("outline", "pillar", "pillar", "back", 1.0, 4, 0.5),
        R("glow_square", "hazard", "accent", "back", 1.7),               // hazard glow
        R("circle", "interactive", "glow", "back", 2.1),                 // portal / orb halos
        Bg("circle", "bgdeco", 3.0, 9, 4, 14, 3.0),                      // big soft background orbs
        Bg("dot", "glow", 0.35, 3, 2, 16, 4.0, "mid"),                   // stars
    };
    return s;
}

Style minimal() {
    Style s;
    s.name = "minimal";
    s.palette = {{{246, 241, 236}}, {{226, 220, 214}}, {{236, 230, 224}}, {{110, 110, 130}}, {{255, 205, 205}},
                 {{96, 96, 118}}, {{255, 220, 214}}, {{255, 170, 165}}, {{176, 208, 255}}, {{205, 214, 240}}, {{228, 236, 250}}};
    s.pulses = false;
    s.rules = {
        R("outline", "edge", "edge", "front", 1.0, 1, 1.0, "all"),
        R("cap", "edge", "accent", "front", 1.0, 1, 1.0, "top"),
        R("square", "interior", "accent", "back", 0.55, 2, 0.7),
        R("slim", "pillar", "pillar", "mid", 1.0, 5),
        R("chip", "hazard", "accent", "back", 1.1),
        R("circle", "interactive", "glow", "back", 1.8),
        Bg("cloud", "bgdeco", 5.0, 12, 5, 13, 3.0),
        Bg("round_cloud", "bgdeco", 3.0, 22, 8, 14, 3.0),
    };
    return s;
}

Style tech() {
    Style s;
    s.name = "tech";
    s.palette = {{{18, 22, 28}}, {{30, 36, 44}}, {{36, 42, 52}}, {{255, 170, 0}}, {{52, 60, 72}},
                 {{255, 170, 0}}, {{40, 48, 60}}, {{255, 140, 0}}, {{80, 200, 255}}, {{70, 80, 96}}, {{34, 42, 54}}};
    s.pulses = false;
    s.rules = {
        R("outline", "edge", "edge", "front", 1.0, 1, 1.0, "all"),
        R("cap", "edge", "accent", "front", 1.0, 1, 1.0, "top"),
        R("brick", "interior", "pillar", "back", 0.9, 3, 0.55),
        R("gear", "interior", "accent", "mid", 0.9, 4, 0.4),
        R("chip", "interior", "edge", "mid", 0.35, 2, 0.45),
        R("link", "pillar", "pillar", "mid", 1.0, 3),
        R("bar", "pillar", "accent", "back", 1.0, 6, 0.8),
        R("gear", "hazard", "accent", "back", 1.6),
        R("gear", "interactive", "glow", "back", 2.4),
        Bg("gear", "bgdeco", 4.0, 14, 3, 14, 3.0),
        Bg("arrow", "bgdeco", 1.2, 26, 4, 12, 2.0, "back"),
    };
    return s;
}

int clampI(double v, int lo, int hi) { return std::max(lo, std::min(hi, (int)std::lround(v))); }
double clampD(double v, double lo, double hi) { return std::max(lo, std::min(hi, v)); }
bool oneOf(const std::vector<std::string>& v, const std::string& s) { return std::find(v.begin(), v.end(), s) != v.end(); }
// Shared by AI replies (allowLearned = false: catalogue kinds only) and stored learned styles (true).
bool parseRule(const json::Value& r, bool allowLearned, Rule& x) {
    int objectId = allowLearned ? clampI(r.getNum("object_id", 0), 0, 100000) : 0;
    x.objectId = objectId;
    x.kind = r.getStr("kind", objectId ? "learned" : "");
    if (!objectId && !isKnownKind(x.kind)) return false;
    x.where = r.getStr("where", "edge");
    if (!oneOf(whereValues(), x.where)) return false;
    x.side = r.getStr("side", "all");
    if (!oneOf({"all", "top", "bottom", "left", "right"}, x.side)) x.side = "all";
    bool ok = false;
    x.color = r.getStr("color", "accent"); slotChannel(x.color, &ok); if (!ok) x.color = "accent";
    x.layer = r.getStr("layer", "mid"); layerZ(x.layer, &ok); if (!ok) x.layer = "mid";
    x.every = clampI(r.getNum("every", 1), 1, 60);
    x.scale = clampD(r.getNum("scale", 1.0), 0.05, 20.0);
    if (!allowLearned) x.scale = clampD(x.scale, 0.1, 8.0);
    x.chance = clampD(r.getNum("chance", 1.0), 0.0, 1.0);
    x.jitter = clampD(r.getNum("jitter", 0.0), 0.0, 6.0);
    x.rotation = clampD(r.getNum("rotation", 0.0), -360.0, 360.0);
    x.rowMin = clampI(r.getNum("row_min", 2), -5, 200);
    x.rowMax = clampI(r.getNum("row_max", 12), x.rowMin, 300);
    x.variant = clampI(r.getNum("variant", -1), -1, 20);
    if (allowLearned) {
        x.dx = clampD(r.getNum("dx", 0), -8.0, 8.0);
        x.dy = clampD(r.getNum("dy", 0), -8.0, 8.0);
        x.support = clampI(r.getNum("support", 0), 0, 10000000);
        x.eligible = clampI(r.getNum("eligible", 0), 0, 10000000);
    }
    return true;
}
}  // namespace

namespace Styles {
const std::vector<std::string>& presetNames() {
    static const std::vector<std::string> n{"neon", "minimal", "tech"};
    return n;
}
Style preset(const std::string& name) {
    if (name == "minimal") return minimal();
    if (name == "tech") return tech();
    return neon();
}
}  // namespace Styles

int slotChannel(const std::string& slot, bool* ok) {
    struct E { const char* n; int ch; };
    static const E t[] = {{"bg", Ch::BG}, {"ground", Ch::G1}, {"ground2", Ch::G2}, {"line", Ch::LINE}, {"obj", Ch::OBJ},
                          {"edge", Ch::EDGE}, {"fill", Ch::FILL}, {"accent", Ch::ACCENT}, {"glow", Ch::GLOW},
                          {"pillar", Ch::PILLAR}, {"bgdeco", Ch::BGDECO}};
    for (auto& e : t) if (slot == e.n) { if (ok) *ok = true; return e.ch; }
    if (ok) *ok = false;
    return Ch::ACCENT;
}

int layerZ(const std::string& layer, bool* ok) {
    struct E { const char* n; int z; };
    static const E t[] = {{"back", Z::B4}, {"mid", Z::B3}, {"front", Z::B2}, {"top", Z::B1}};
    for (auto& e : t) if (layer == e.n) { if (ok) *ok = true; return e.z; }
    if (ok) *ok = false;
    return Z::B3;
}

const std::vector<std::string>& whereValues() {
    static const std::vector<std::string> w{"edge", "interior", "pillar", "hazard", "portal", "orb", "pad",
                                            "interactive", "background", "ground"};
    return w;
}

namespace {
double luminance(const RGB& c) {
    auto f = [](int v) { double x = v / 255.0; return x <= 0.03928 ? x / 12.92 : std::pow((x + 0.055) / 1.055, 2.4); };
    return 0.2126 * f(c[0]) + 0.7152 * f(c[1]) + 0.0722 * f(c[2]);
}
}  // namespace

double contrastRatio(const RGB& a, const RGB& b) {
    double x = luminance(a), y = luminance(b);
    return (std::max(x, y) + 0.05) / (std::min(x, y) + 0.05);
}

RGB ensureContrast(RGB c, const RGB& bg, double minRatio) {
    int target = contrastRatio({{255, 255, 255}}, bg) >= contrastRatio({{0, 0, 0}}, bg) ? 255 : 0;
    RGB start = c;
    for (int step = 1; step <= 20 && contrastRatio(c, bg) < minRatio; ++step)
        for (int i = 0; i < 3; ++i) c[i] = (int)std::lround(start[i] + (target - start[i]) * step / 20.0);
    return c;
}

bool parseColor(const json::Value& v, RGB& out) {
    if (v.type == json::Value::Arr && v.a.size() >= 3) {
        for (int i = 0; i < 3; ++i) {
            if (v.a[i].type != json::Value::Num) return false;
            out[i] = clampI(v.a[i].n, 0, 255);
        }
        return true;
    }
    if (v.type == json::Value::Str) {
        std::string s = v.s;
        if (!s.empty() && s[0] == '#') s.erase(0, 1);
        if (s.size() != 6) return false;
        for (char c : s) if (!std::isxdigit((unsigned char)c)) return false;
        unsigned n = (unsigned)std::strtoul(s.c_str(), nullptr, 16);
        out = {{(int)((n >> 16) & 255), (int)((n >> 8) & 255), (int)(n & 255)}};
        return true;
    }
    return false;
}

std::string toHex(const RGB& c) {
    char b[16];
    std::snprintf(b, sizeof b, "#%02X%02X%02X", c[0], c[1], c[2]);
    return b;
}

Style styleFromJson(const json::Value& j, const Style& base, const std::vector<Style>* library) {
    if (j.type != json::Value::Obj) throw std::runtime_error("style must be a JSON object");
    Style s = base;
    if (auto b = j.get("base"); b && b->type == json::Value::Str) {
        if (oneOf(Styles::presetNames(), b->s)) s = Styles::preset(b->s);
        else if (library) for (auto& l : *library) if (l.name == b->s) { s = l; break; }
    }
    std::string nm = j.getStr("name");
    if (!nm.empty()) s.name = nm.substr(0, 32);

    if (auto p = j.get("palette"); p && p->type == json::Value::Obj) {
        struct F { const char* key; RGB* dst; };
        F fields[] = {{"bg", &s.palette.bg}, {"ground", &s.palette.ground}, {"ground2", &s.palette.ground2},
                      {"line", &s.palette.line}, {"obj", &s.palette.obj}, {"edge", &s.palette.edge},
                      {"fill", &s.palette.fill}, {"accent", &s.palette.accent}, {"glow", &s.palette.glow},
                      {"pillar", &s.palette.pillar}, {"bgdeco", &s.palette.bgdeco}};
        for (auto& f : fields) if (auto c = p->get(f.key)) { RGB t; if (parseColor(*c, t)) *f.dst = t; }
    }
    if (auto pu = j.get("pulses"); pu && pu->type == json::Value::Bool) s.pulses = pu->b;
    s.bpm = clampI(j.getNum("bpm", s.bpm), 60, 220);

    auto rules = j.get("rules");
    if (rules && rules->type == json::Value::Arr) {
        std::vector<Rule> parsed;
        for (auto& r : rules->a) {
            if (r.type != json::Value::Obj) continue;
            Rule x;
            if (!parseRule(r, false, x)) continue;
            parsed.push_back(x);
            if (parsed.size() >= 24) break;
        }
        bool keep = true;
        if (auto k = j.get("keep_base_rules"); k && k->type == json::Value::Bool) keep = k->b;
        if (!parsed.empty()) {
            if (keep) s.rules.insert(s.rules.end(), parsed.begin(), parsed.end());
            else s.rules = parsed;
        }
    }
    return s;
}


json::Value styleToJson(const Style& st) {
    using json::Value;
    Value root = Value::object();
    root.set("format", Value::num(1)).set("name", Value::str(st.name)).set("learned", Value::boolean(st.learned));
    root.set("pulses", Value::boolean(st.pulses)).set("bpm", Value::num(st.bpm));
    const Palette& p = st.palette;
    Value pal = Value::object();
    struct F { const char* k; const RGB* c; };
    F f[] = {{"bg", &p.bg}, {"ground", &p.ground}, {"ground2", &p.ground2}, {"line", &p.line}, {"obj", &p.obj},
             {"edge", &p.edge}, {"fill", &p.fill}, {"accent", &p.accent}, {"glow", &p.glow},
             {"pillar", &p.pillar}, {"bgdeco", &p.bgdeco}};
    for (auto& e : f) pal.set(e.k, Value::str(toHex(*e.c)));
    root.set("palette", pal);
    Value rules = Value::array();
    for (auto& r : st.rules) {
        Value o = Value::object();
        o.set("kind", Value::str(r.kind)).set("where", Value::str(r.where)).set("side", Value::str(r.side));
        o.set("color", Value::str(r.color)).set("layer", Value::str(r.layer)).set("every", Value::num(r.every));
        o.set("scale", Value::num(r.scale)).set("chance", Value::num(r.chance)).set("jitter", Value::num(r.jitter));
        o.set("rotation", Value::num(r.rotation)).set("row_min", Value::num(r.rowMin)).set("row_max", Value::num(r.rowMax));
        o.set("variant", Value::num(r.variant));
        if (r.objectId) {
            o.set("object_id", Value::num(r.objectId)).set("dx", Value::num(r.dx)).set("dy", Value::num(r.dy));
            o.set("support", Value::num(r.support)).set("eligible", Value::num(r.eligible));
        }
        rules.push(o);
    }
    root.set("rules", rules);
    return root;
}

Style styleFromStoredJson(const json::Value& j) {
    if (j.type != json::Value::Obj) throw std::runtime_error("stored style must be a JSON object");
    Style s = Styles::preset("neon");  // palette defaults for any missing slot
    s.rules.clear();
    s.name = j.getStr("name", "learned").substr(0, 32);
    if (auto l = j.get("learned"); l && l->type == json::Value::Bool) s.learned = l->b;
    if (auto pu = j.get("pulses"); pu && pu->type == json::Value::Bool) s.pulses = pu->b;
    s.bpm = clampI(j.getNum("bpm", 128), 60, 220);
    if (auto p = j.get("palette"); p && p->type == json::Value::Obj) {
        struct F { const char* key; RGB* dst; };
        F fields[] = {{"bg", &s.palette.bg}, {"ground", &s.palette.ground}, {"ground2", &s.palette.ground2},
                      {"line", &s.palette.line}, {"obj", &s.palette.obj}, {"edge", &s.palette.edge},
                      {"fill", &s.palette.fill}, {"accent", &s.palette.accent}, {"glow", &s.palette.glow},
                      {"pillar", &s.palette.pillar}, {"bgdeco", &s.palette.bgdeco}};
        for (auto& f : fields) if (auto c = p->get(f.key)) { RGB t; if (parseColor(*c, t)) *f.dst = t; }
    }
    if (auto rules = j.get("rules"); rules && rules->type == json::Value::Arr) {
        for (auto& r : rules->a) {
            Rule x;
            if (r.type == json::Value::Obj && parseRule(r, true, x)) s.rules.push_back(x);
            if (s.rules.size() >= 64) break;
        }
    }
    return s;
}

}  // namespace autodeco
