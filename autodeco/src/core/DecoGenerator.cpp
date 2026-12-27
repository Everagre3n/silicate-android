#include "DecoGenerator.hpp"

#include <algorithm>
#include <cmath>

#include "DecoCatalog.hpp"
#include "LayoutAnalyzer.hpp"
#include "Rng.hpp"

namespace autodeco {

namespace {

struct Ctx {
    const Layout& L;
    const Style& S;
    DecoPlan& plan;
    std::vector<long long> solidSorted;
    int ruleIndex = 0;
    Rng rng{1};

    bool full() {
        if ((int)plan.objects.size() >= MAX_DECO_OBJECTS) { plan.truncated = true; return true; }
        return false;
    }
};

const DecoVariant& pick(const std::vector<DecoVariant>& v, const Rule& r, Rng& rng) {
    if (r.variant >= 0) return v[(size_t)r.variant % v.size()];
    return v[(size_t)rng.randint(0, (int)v.size() - 1)];
}

// scale so the object's longest side measures `rule.scale` cells
double fit(const DecoVariant& v, const Rule& r) {
    double m = std::max(v.w, v.h);
    return m > 0 ? (CELL / m) * r.scale : r.scale;
}

void emit(Ctx& c, const Rule& r, const DecoVariant& v, double x, double y, double rotation) {
    if (c.full()) return;
    bool ok;
    Placement p;
    p.id = v.id;
    p.x = x; p.y = y;
    p.scale = fit(v, r);
    p.rotation = rotation;
    if (r.objectId > 0) {  // learned rule: exact object, absolute scale/rotation, learned offset from the anchor
        p.x = x + r.dx * CELL;
        p.y = y + r.dy * CELL;
        p.scale = r.scale;
        p.rotation = r.rotation;
    }
    p.channel = slotChannel(r.color, &ok);
    p.zLayer = layerZ(r.layer, &ok);
    p.zOrder = c.ruleIndex;
    c.plan.objects.push_back(p);
}

double cx(int cell) { return cell * CELL + CELL / 2; }

void ruleEdge(Ctx& c, const Rule& r, const std::vector<DecoVariant>& vars) {
    for (auto k : c.solidSorted) {
        int x = keyX(k), y = keyY(k);
        bool top = !c.L.isSolid(x, y + 1), bottom = !c.L.isSolid(x, y - 1);
        bool left = !c.L.isSolid(x - 1, y), right = !c.L.isSolid(x + 1, y);
        if (!(top || bottom || left || right)) continue;
        if (r.chance < 1.0 && c.rng.random() > r.chance) continue;
        const DecoVariant& v = pick(vars, r, c.rng);
        double s = fit(v, r);
        double w = v.w * s, h = v.h * s;
        double px = cx(x), py = cx(y);
        if (r.objectId > 0) {  // learned: the side only decides eligibility; the offset was learned
            bool eligible = r.side == "all" || (r.side == "top" && top) || (r.side == "bottom" && bottom) ||
                            (r.side == "left" && left) || (r.side == "right" && right);
            if (eligible) emit(c, r, v, px, py, 0);
            if (c.full()) return;
            continue;
        }
        if (r.side == "all") {
            if ((x + y) % r.every) continue;
            emit(c, r, v, px, py, r.rotation);
        } else if (r.side == "top" && top) {
            if (x % r.every) continue;
            emit(c, r, v, px, py + CELL / 2 - h / 2, r.rotation);
        } else if (r.side == "bottom" && bottom) {
            if (x % r.every) continue;
            emit(c, r, v, px, py - CELL / 2 + h / 2, r.rotation + 180);
        } else if (r.side == "left" && left) {
            if (y % r.every) continue;
            emit(c, r, v, px - CELL / 2 + h / 2, py, r.rotation + 90);
        } else if (r.side == "right" && right) {
            if (y % r.every) continue;
            emit(c, r, v, px + CELL / 2 - h / 2, py, r.rotation - 90);
        }
        (void)w;
        if (c.full()) return;
    }
}

void ruleInterior(Ctx& c, const Rule& r, const std::vector<DecoVariant>& vars) {
    for (auto k : c.solidSorted) {
        int x = keyX(k), y = keyY(k);
        if (!(c.L.isSolid(x, y + 1) && c.L.isSolid(x, y - 1) && c.L.isSolid(x - 1, y) && c.L.isSolid(x + 1, y))) continue;
        if (x % r.every || y % r.every) continue;
        if (r.chance < 1.0 && c.rng.random() > r.chance) continue;
        double jx = r.jitter ? (c.rng.random() - 0.5) * r.jitter * CELL : 0;
        double jy = r.jitter ? (c.rng.random() - 0.5) * r.jitter * CELL : 0;
        emit(c, r, pick(vars, r, c.rng), cx(x) + jx, cx(y) + jy, r.rotation);
        if (c.full()) return;
    }
}

void rulePillar(Ctx& c, const Rule& r, const std::vector<DecoVariant>& vars) {
    for (auto& p : c.L.platforms) {
        if (p.supported || p.r.y0 <= 0 || p.r.width() < 2) continue;
        std::vector<int> cols{p.r.x0, p.r.x1};
        for (int x = p.r.x0 + r.every; x < p.r.x1; x += r.every) cols.push_back(x);
        std::sort(cols.begin(), cols.end());
        cols.erase(std::unique(cols.begin(), cols.end()), cols.end());
        for (int x : cols) {
            for (int y = p.r.y0 - 1; y >= 0; --y) {
                if (c.L.isSolid(x, y)) break;
                if (r.chance < 1.0 && c.rng.random() > r.chance) continue;
                emit(c, r, pick(vars, r, c.rng), cx(x), cx(y), r.rotation);
                if (c.full()) return;
            }
        }
    }
}

void ruleMarkers(Ctx& c, const Rule& r, const std::vector<DecoVariant>& vars, const std::vector<const std::vector<Marker>*>& lists) {
    for (auto* list : lists) {
        for (auto& m : *list) {
            if (r.chance < 1.0 && c.rng.random() > r.chance) continue;
            double jx = r.jitter ? (c.rng.random() - 0.5) * r.jitter * CELL : 0;
            double jy = r.jitter ? (c.rng.random() - 0.5) * r.jitter * CELL : 0;
            emit(c, r, pick(vars, r, c.rng), m.x + jx, m.y + jy, r.rotation);
            if (c.full()) return;
        }
    }
}

void ruleBackground(Ctx& c, const Rule& r, const std::vector<DecoVariant>& vars) {
    int x0 = c.L.bounds.x0, x1 = c.L.bounds.x1;
    int lo = r.rowMin, hi = std::max(r.rowMin, r.rowMax);
    for (int x = x0; x <= x1; x += r.every) {
        if (r.chance < 1.0 && c.rng.random() > r.chance) continue;
        double jx = (c.rng.random() - 0.5) * r.jitter * 2 * CELL;
        int row = c.rng.randint(lo, hi);
        double px = cx(x) + jx, py = cx(row) + (c.rng.random() - 0.5) * r.jitter * CELL;
        int cellX = (int)std::floor(px / CELL), cellY = (int)std::floor(py / CELL);
        if (c.L.isSolid(cellX, cellY)) continue;  // don't bury it inside a block
        emit(c, r, pick(vars, r, c.rng), px, py, r.rotation + (r.jitter > 0 ? (c.rng.random() - 0.5) * 30 : 0));
        if (c.full()) return;
    }
}

void ruleGround(Ctx& c, const Rule& r, const std::vector<DecoVariant>& vars) {
    for (int x = c.L.bounds.x0; x <= c.L.bounds.x1; x += r.every) {
        if (c.L.isSolid(x, 0)) continue;
        if (r.chance < 1.0 && c.rng.random() > r.chance) continue;
        emit(c, r, pick(vars, r, c.rng), cx(x), cx(0), r.rotation);
        if (c.full()) return;
    }
}

void addColors(const Style& S, DecoPlan& plan) {
    const Palette& p = S.palette;
    plan.colors = {{Ch::BG, p.bg}, {Ch::G1, p.ground}, {Ch::G2, p.ground2}, {Ch::LINE, p.line}, {Ch::OBJ, p.obj},
                   {Ch::EDGE, p.edge}, {Ch::FILL, p.fill}, {Ch::ACCENT, p.accent}, {Ch::GLOW, p.glow},
                   {Ch::PILLAR, p.pillar}, {Ch::BGDECO, p.bgdeco}};
}

}  // namespace

DecoPlan DecoGenerator::generate(const Layout& L, const Style& S, uint64_t seed, const std::unordered_set<int>* allowed) {
    DecoPlan plan;
    addColors(S, plan);
    if (L.empty()) return plan;

    Ctx c{L, S, plan, {}, 0, Rng(seed)};
    c.solidSorted.assign(L.solid.begin(), L.solid.end());
    std::sort(c.solidSorted.begin(), c.solidSorted.end(), [](long long a, long long b) {
        return keyX(a) != keyX(b) ? keyX(a) < keyX(b) : keyY(a) < keyY(b);
    });

    for (size_t i = 0; i < S.rules.size() && !c.full(); ++i) {
        const Rule& r = S.rules[i];
        std::vector<DecoVariant> learnedVariant;
        const std::vector<DecoVariant>* vars = nullptr;
        if (r.objectId > 0) {
            learnedVariant.push_back({r.objectId, (float)CELL, (float)CELL});
            vars = &learnedVariant;
        } else {
            vars = decoVariants(r.kind);
            if (vars && allowed) {  // keep only objects the game confirmed are decoration
                for (auto& v : *vars) if (allowed->count(v.id)) learnedVariant.push_back(v);
                if (learnedVariant.empty()) { ++plan.skippedRules; continue; }
                vars = &learnedVariant;
            }
        }
        if (!vars || vars->empty()) continue;
        c.ruleIndex = (int)i;
        c.rng = Rng(seed * 1315423911ull + i * 2654435761ull + 17);
        if (r.where == "edge") ruleEdge(c, r, *vars);
        else if (r.where == "interior") ruleInterior(c, r, *vars);
        else if (r.where == "pillar") rulePillar(c, r, *vars);
        else if (r.where == "hazard") ruleMarkers(c, r, *vars, {&L.hazards});
        else if (r.where == "portal") ruleMarkers(c, r, *vars, {&L.portals});
        else if (r.where == "orb") ruleMarkers(c, r, *vars, {&L.orbs});
        else if (r.where == "pad") ruleMarkers(c, r, *vars, {&L.pads});
        else if (r.where == "interactive") ruleMarkers(c, r, *vars, {&L.portals, &L.orbs, &L.pads});
        else if (r.where == "background") ruleBackground(c, r, *vars);
        else if (r.where == "ground") ruleGround(c, r, *vars);
    }

    // Start-of-level colour triggers (instant), so the theme applies on playtest. Removed with the group.
    double tx = std::min(0, L.bounds.x0) * CELL, ty = (L.bounds.y1 + 8) * CELL;
    for (auto& cc : plan.colors) {
        TriggerPlacement t;
        t.type = TriggerPlacement::Color;
        t.x = tx; t.y = ty; t.channel = cc.channel; t.rgb = cc.rgb; t.duration = 0;
        plan.triggers.push_back(t);
    }

    // Beat pulses on the glow channel (1x speed assumed: 311.58 units/s).
    if (S.pulses) {
        double barUnits = (4 * 60.0 / S.bpm) * 311.58;
        double span = (L.bounds.x1 - L.bounds.x0 + 1) * CELL;
        while (span / barUnits > 300) barUnits *= 2;  // cap trigger count
        for (double x = L.bounds.x0 * CELL; x < (L.bounds.x1 + 1) * CELL; x += barUnits) {
            TriggerPlacement t;
            t.type = TriggerPlacement::Pulse;
            t.x = x; t.y = ty + CELL; t.channel = Ch::GLOW; t.rgb = S.palette.accent;
            t.duration = 0; t.hold = 0.05; t.fadeOut = 0.35;
            plan.triggers.push_back(t);
        }
    }
    return plan;
}

DecoPlan DecoGenerator::generatePreset(const Layout& L, const std::string& preset, uint64_t seed) {
    return generate(L, Styles::preset(preset), seed);
}

}  // namespace autodeco
