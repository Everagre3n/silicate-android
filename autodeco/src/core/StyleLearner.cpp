#include "StyleLearner.hpp"

#include <algorithm>
#include <climits>
#include <cmath>
#include <map>
#include <tuple>

#include "LayoutAnalyzer.hpp"

namespace autodeco {

namespace {

struct Sample {
    std::string where, side;  // where: edge|interior|pillar|hazard|interactive|background
    int id = 0;
    double scale = 1, rotation = 0, dx = 0, dy = 0, x = 0, y = 0;  // x,y: world position (background)
    int cell = 0;
    std::string layer;
};

std::string layerName(int z) {
    if (z <= -3) return "back";
    if (z <= 0) return "mid";   // B3 and the default layer
    if (z <= 2) return "front";
    return "top";
}

std::string colorFor(const std::string& where) {
    if (where == "edge") return "edge";
    if (where == "interior") return "fill";
    if (where == "pillar") return "pillar";
    if (where == "hazard") return "accent";
    if (where == "interactive") return "glow";
    return "bgdeco";
}

double median(std::vector<double> v) {
    if (v.empty()) return 0;
    std::sort(v.begin(), v.end());
    size_t n = v.size();
    return n % 2 ? v[n / 2] : (v[n / 2 - 1] + v[n / 2]) / 2;
}
double quantile(std::vector<double> v, double q) {
    if (v.empty()) return 0;
    std::sort(v.begin(), v.end());
    return v[(size_t)std::lround(q * (v.size() - 1))];
}
double roundTo(double v, double step) { return std::round(v / step) * step; }

double dist(double ax, double ay, double bx, double by) { return std::hypot(ax - bx, ay - by); }

// Which anchor/relationship does this decoration have to the structure?
Sample classify(const RawObject& d, const Layout& L) {
    Sample s;
    s.id = d.id;
    s.scale = d.scale > 0 ? d.scale : 1;
    s.rotation = std::fmod(d.rotation, 360.0);
    s.layer = layerName(d.zLayer);
    s.x = d.x; s.y = d.y;
    int cx = (int)std::floor(d.x / CELL), cy = (int)std::floor(d.y / CELL);

    // 1. halo around a hazard / portal / orb / pad
    auto nearest = [&](const std::vector<Marker>& v, const Marker*& best) {
        double bd = 1e18;
        for (auto& m : v) { double dd = dist(d.x, d.y, m.x, m.y); if (dd < bd) { bd = dd; best = &m; } }
        return bd;
    };
    const Marker* hz = nullptr; const Marker* inter = nullptr; const Marker* t;
    double dh = nearest(L.hazards, hz), di = 1e18;
    for (auto* list : {&L.portals, &L.orbs, &L.pads}) { t = nullptr; double dd = nearest(*list, t); if (dd < di) { di = dd; inter = t; } }
    if (std::min(dh, di) <= 1.6 * CELL && !L.isSolid(cx, cy)) {
        const Marker* m = dh <= di ? hz : inter;
        s.where = dh <= di ? "hazard" : "interactive";
        s.dx = (d.x - m->x) / CELL; s.dy = (d.y - m->y) / CELL;
        return s;
    }

    // 2. inside or on a block
    if (L.isSolid(cx, cy)) {
        bool top = !L.isSolid(cx, cy + 1), bottom = !L.isSolid(cx, cy - 1), left = !L.isSolid(cx - 1, cy), right = !L.isSolid(cx + 1, cy);
        double ox = (d.x - (cx * CELL + CELL / 2)) / CELL, oy = (d.y - (cy * CELL + CELL / 2)) / CELL;
        s.dx = ox; s.dy = oy; s.cell = 0;
        if (!(top || bottom || left || right)) { s.where = "interior"; s.side = "all"; return s; }
        s.where = "edge";
        if (std::hypot(ox, oy) < 0.25) { s.side = "all"; return s; }
        double bestDot = -1e9; std::string bestSide = "all";
        auto consider = [&](bool exposed, double dot, const char* name) { if (exposed && dot > bestDot) { bestDot = dot; bestSide = name; } };
        consider(top, oy, "top"); consider(bottom, -oy, "bottom"); consider(left, -ox, "left"); consider(right, ox, "right");
        s.side = bestSide;
        return s;
    }

    // 3. hugging a block from outside (e.g. a cap sitting on top of it)
    struct N { int dx, dy; const char* side; };
    const N nb[] = {{0, -1, "top"}, {0, 1, "bottom"}, {1, 0, "left"}, {-1, 0, "right"}};  // neighbour solid -> side of that block
    double bd = 1e18; const N* best = nullptr;
    for (auto& n : nb) {
        int ax = cx + n.dx, ay = cy + n.dy;
        if (!L.isSolid(ax, ay)) continue;
        double dd = dist(d.x, d.y, ax * CELL + CELL / 2, ay * CELL + CELL / 2);
        if (dd < bd) { bd = dd; best = &n; }
    }
    // 4. under a floating platform -> support pillar (checked before 3 when it is clearly below the platform)
    for (auto& p : L.platforms) {
        if (p.supported || p.r.y0 <= 0 || p.r.width() < 2) continue;
        if (cx >= p.r.x0 && cx <= p.r.x1 && cy <= p.r.y0 - 2 && cy >= 0) {
            s.where = "pillar"; s.side = "all";
            s.dx = (d.x - (cx * CELL + CELL / 2)) / CELL; s.dy = (d.y - (cy * CELL + CELL / 2)) / CELL;
            return s;
        }
    }
    if (best && bd <= 1.2 * CELL) {
        int ax = cx + best->dx, ay = cy + best->dy;
        s.where = "edge"; s.side = best->side;
        s.dx = (d.x - (ax * CELL + CELL / 2)) / CELL; s.dy = (d.y - (ay * CELL + CELL / 2)) / CELL;
        return s;
    }

    // 5. everything else is background
    s.where = "background"; s.side = "all";
    return s;
}

// How many spots in this layout could host each kind of rule (denominator for "how often is it used").
struct Eligible {
    int edge[5] = {0, 0, 0, 0, 0};  // all, top, bottom, left, right
    int interior = 0, pillar = 0, hazard = 0, interactive = 0;
};

int sideIndex(const std::string& s) { return s == "top" ? 1 : s == "bottom" ? 2 : s == "left" ? 3 : s == "right" ? 4 : 0; }

Eligible countEligible(const Layout& L) {
    Eligible e;
    for (auto k : L.solid) {
        int x = keyX(k), y = keyY(k);
        bool top = !L.isSolid(x, y + 1), bottom = !L.isSolid(x, y - 1), left = !L.isSolid(x - 1, y), right = !L.isSolid(x + 1, y);
        if (!(top || bottom || left || right)) { ++e.interior; continue; }
        ++e.edge[0];
        e.edge[1] += top; e.edge[2] += bottom; e.edge[3] += left; e.edge[4] += right;
    }
    for (auto& p : L.platforms) {
        if (p.supported || p.r.y0 <= 0 || p.r.width() < 2) continue;
        for (int x = p.r.x0; x <= p.r.x1; ++x)
            for (int y = p.r.y0 - 2; y >= 0 && !L.isSolid(x, y); --y) ++e.pillar;
    }
    e.hazard = (int)L.hazards.size();
    e.interactive = (int)(L.portals.size() + L.orbs.size() + L.pads.size());
    return e;
}

using Key = std::tuple<std::string, std::string, int, int, int, std::string>;  // where, side, id, scale*20, rot/15, layer

Key keyOf(const Sample& s) {
    // Background pieces are scattered with random scale/tilt, so they are grouped by object only.
    if (s.where == "background") return {s.where, "all", s.id, 0, 0, s.layer};
    return {s.where, s.side, s.id, (int)std::lround(s.scale * 20), (int)std::lround(s.rotation / 15.0), s.layer};
}

}  // namespace

LearnResult StyleLearner::learn(const std::vector<RawObject>& objects, const Palette& palette, const std::string& name) {
    LearnResult res;
    res.style.name = name.empty() ? "learned" : name.substr(0, 32);
    res.style.palette = palette;
    res.style.learned = true;

    std::vector<RawObject> gameplay, deco;
    for (auto& o : objects) (o.isDecoration ? deco : gameplay).push_back(o);
    res.decorations = (int)deco.size();
    if ((int)deco.size() < MIN_DECORATIONS) {
        res.summary = "Found only " + std::to_string(deco.size()) + " decoration objects; need at least " +
                      std::to_string(MIN_DECORATIONS) + " to learn a style.";
        return res;
    }
    Layout L = LayoutAnalyzer::analyze(gameplay);
    if (L.solid.empty() && L.hazards.empty()) {
        res.summary = "The level has no gameplay objects to relate the decoration to.";
        return res;
    }
    Eligible el = countEligible(L);

    std::map<Key, std::vector<Sample>> groups;
    for (auto& d : deco) {
        Sample s = classify(d, L);
        groups[keyOf(s)].push_back(s);
    }

    // Background objects are pooled across variants: overall spacing and height range come from all of them,
    // and each distinct object gets a share of that density in proportion to how often it was used.
    std::vector<double> bgX, bgRows;
    for (auto& kv : groups) {
        if (std::get<0>(kv.first) != "background") continue;
        for (auto& s : kv.second) { bgX.push_back(s.x / CELL); bgRows.push_back(s.y / CELL); }
    }
    std::sort(bgX.begin(), bgX.end());
    double bgGap = 0;
    if (bgX.size() >= 3) {
        std::vector<double> gaps;
        for (size_t i = 1; i < bgX.size(); ++i) gaps.push_back(bgX[i] - bgX[i - 1]);
        bgGap = std::max(1.0, median(gaps));
    }

    struct Cand { Rule rule; int support; };
    std::vector<Cand> cands;
    int minSupport = std::max(2, (int)deco.size() / 100);
    for (auto& [k, samples] : groups) {
        int n = (int)samples.size();
        if (n < minSupport) continue;
        const Sample& f = samples.front();
        Rule r;
        r.kind = "learned"; r.objectId = f.id; r.where = f.where; r.side = f.side.empty() ? "all" : f.side;
        r.color = colorFor(f.where); r.layer = f.layer; r.scale = std::max(0.05, roundTo(f.scale, 0.05));
        r.rotation = roundTo(f.rotation, 15.0);
        if (r.where == "background") {
            std::vector<double> sc;
            for (auto& s : samples) sc.push_back(s.scale);
            r.scale = std::max(0.05, roundTo(median(sc), 0.05));
            r.rotation = 0;
        }
        r.support = n;
        std::vector<double> dxs, dys;
        for (auto& s : samples) { dxs.push_back(s.dx); dys.push_back(s.dy); }
        r.dx = roundTo(median(dxs), 0.05); r.dy = roundTo(median(dys), 0.05);

        int eligible = 0;
        if (r.where == "edge") eligible = el.edge[sideIndex(r.side)];
        else if (r.where == "interior") eligible = el.interior;
        else if (r.where == "pillar") eligible = el.pillar;
        else if (r.where == "hazard") eligible = el.hazard;
        else if (r.where == "interactive") eligible = el.interactive;

        if (r.where == "background") {
            if (n < 2 || bgGap <= 0) continue;
            r.every = std::max(1, std::min(60, (int)std::lround(bgGap * (double)bgX.size() / n)));
            r.rowMin = (int)std::floor(quantile(bgRows, 0.05)); r.rowMax = (int)std::ceil(quantile(bgRows, 0.95));
            r.rowMax = std::max(r.rowMax, r.rowMin);
            r.chance = 1.0; r.jitter = 1.0;
            r.dx = r.dy = 0;
            r.eligible = 0;
        } else {
            if (eligible <= 0) continue;
            r.eligible = eligible;
            r.chance = std::min(1.0, (double)n / eligible);
            r.every = 1;
        }
        cands.push_back({r, n});
    }
    std::sort(cands.begin(), cands.end(), [](const Cand& a, const Cand& b) { return a.support > b.support; });
    if (cands.size() > 14) cands.resize(14);
    // keep layering order stable: back-to-front
    std::stable_sort(cands.begin(), cands.end(), [](const Cand& a, const Cand& b) {
        auto z = [](const std::string& l) { return l == "back" ? 0 : l == "mid" ? 1 : l == "front" ? 2 : 3; };
        return z(a.rule.layer) < z(b.rule.layer);
    });
    for (auto& c : cands) res.style.rules.push_back(c.rule);
    res.rules = (int)res.style.rules.size();

    std::map<std::string, int> byWhere;
    for (auto& c : cands) byWhere[c.rule.where] += c.support;
    res.summary = "Studied " + std::to_string(deco.size()) + " decorations, learned " + std::to_string(res.rules) + " patterns";
    if (!byWhere.empty()) {
        res.summary += " (";
        bool first = true;
        for (auto& [w, n] : byWhere) { res.summary += (first ? "" : ", ") + w + " " + std::to_string(n); first = false; }
        res.summary += ")";
    }
    res.summary += ".";
    if (res.rules == 0) res.summary = "Studied " + std::to_string(deco.size()) + " decorations but found no repeated patterns to learn.";
    return res;
}

Style StyleLearner::merge(const Style& a, const Style& b) {
    Style out = a;
    out.learned = true;
    for (auto& rb : b.rules) {
        bool merged = false;
        for (auto& ra : out.rules) {
            if (ra.objectId != rb.objectId || ra.objectId == 0 || ra.where != rb.where || ra.side != rb.side ||
                ra.layer != rb.layer || std::fabs(ra.scale - rb.scale) > 0.051 || std::fabs(ra.rotation - rb.rotation) > 7.5)
                continue;
            int sa = std::max(1, ra.support), sb = std::max(1, rb.support);
            double tot = sa + sb;
            ra.dx = (ra.dx * sa + rb.dx * sb) / tot;
            ra.dy = (ra.dy * sa + rb.dy * sb) / tot;
            if (ra.where == "background") {
                ra.every = std::max(1, (int)std::lround((ra.every * sa + rb.every * sb) / tot));
                ra.rowMin = std::min(ra.rowMin, rb.rowMin);
                ra.rowMax = std::max(ra.rowMax, rb.rowMax);
            } else {
                ra.eligible += rb.eligible;
                ra.chance = ra.eligible > 0 ? std::min(1.0, (double)(ra.support + rb.support) / ra.eligible) : ra.chance;
            }
            ra.support += rb.support;
            merged = true;
            break;
        }
        if (!merged && out.rules.size() < 24) out.rules.push_back(rb);
    }
    return out;
}

}  // namespace autodeco
