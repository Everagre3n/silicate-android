#include "LayoutAnalyzer.hpp"

#include <algorithm>
#include <climits>
#include <cmath>
#include <map>
#include <queue>

#include "DecoCatalog.hpp"
#include "Json.hpp"

namespace autodeco {

namespace {
int cellOf(double v) { return (int)std::floor(v / CELL); }
}  // namespace

Category LayoutAnalyzer::classify(const RawObject& o) {
    if (isPortalId(o.id)) return Category::Portal;
    if (isOrbId(o.id)) return Category::Orb;
    if (isPadId(o.id)) return Category::Pad;
    if (o.isHazard || isHazardId(o.id)) return Category::Hazard;
    if (o.isSolid && !o.isDecoration) return Category::Solid;
    return Category::Other;
}

Layout LayoutAnalyzer::analyze(const std::vector<RawObject>& objects) {
    Layout L;
    L.objectCount = (int)objects.size();
    int minX = INT_MAX, minY = INT_MAX, maxX = INT_MIN, maxY = INT_MIN;

    auto mark = [&](std::vector<Marker>& dst, const RawObject& o) {
        Marker m;
        m.id = o.id; m.x = o.x; m.y = o.y; m.cx = cellOf(o.x); m.cy = cellOf(o.y);
        dst.push_back(m);
    };
    for (auto& o : objects) {
        int cx = cellOf(o.x), cy = cellOf(o.y);
        minX = std::min(minX, cx); maxX = std::max(maxX, cx);
        minY = std::min(minY, cy); maxY = std::max(maxY, cy);
        switch (classify(o)) {
            case Category::Solid: L.solid.insert(cellKey(cx, cy)); break;
            case Category::Hazard: mark(L.hazards, o); break;
            case Category::Portal: mark(L.portals, o); break;
            case Category::Orb: mark(L.orbs, o); break;
            case Category::Pad: mark(L.pads, o); break;
            case Category::Other: break;
        }
    }
    if (objects.empty()) return L;
    L.bounds = {minX, minY, maxX, maxY};

    // Rows of solid cells -> maximal horizontal runs.
    std::map<int, std::vector<int>> rows;  // y -> xs
    for (auto k : L.solid) rows[keyY(k)].push_back(keyX(k));

    // Merge runs vertically into rectangles (same x extent in consecutive rows).
    struct Open { int x0, x1, y0, y1; };
    std::vector<Rect> rects;
    std::vector<Open> open;
    int prevY = INT_MIN;
    for (auto& kv : rows) {
        int y = kv.first;
        auto xs = kv.second;
        std::sort(xs.begin(), xs.end());
        std::vector<std::pair<int, int>> runs;
        for (size_t i = 0; i < xs.size();) {
            size_t j = i;
            while (j + 1 < xs.size() && xs[j + 1] == xs[j] + 1) ++j;
            runs.push_back({xs[i], xs[j]});
            i = j + 1;
        }
        std::vector<Open> next;
        for (auto& run : runs) {
            bool extended = false;
            if (prevY != INT_MIN && y == prevY + 1) {
                for (auto& o : open) {
                    if (o.x0 == run.first && o.x1 == run.second && o.y1 == y - 1) {
                        o.y1 = y; next.push_back(o); o.x0 = INT_MIN; extended = true; break;
                    }
                }
            }
            if (!extended) next.push_back({run.first, run.second, y, y});
        }
        for (auto& o : open) if (o.x0 != INT_MIN) rects.push_back({o.x0, o.y0, o.x1, o.y1});
        open = std::move(next);
        prevY = y;
    }
    for (auto& o : open) rects.push_back({o.x0, o.y0, o.x1, o.y1});

    // Connected components (4-neighbour) for the contiguous-region bounding boxes.
    std::unordered_set<long long> seen;
    std::map<long long, int> compOf;
    for (auto k : L.solid) {
        if (seen.count(k)) continue;
        int sx = keyX(k), sy = keyY(k);
        Component comp;
        comp.bbox = {sx, sy, sx, sy};
        int id = (int)L.components.size();
        std::queue<std::pair<int, int>> q;
        q.push({sx, sy}); seen.insert(k);
        while (!q.empty()) {
            auto [cx, cy] = q.front(); q.pop();
            compOf[cellKey(cx, cy)] = id;
            comp.cells++;
            comp.bbox.x0 = std::min(comp.bbox.x0, cx); comp.bbox.x1 = std::max(comp.bbox.x1, cx);
            comp.bbox.y0 = std::min(comp.bbox.y0, cy); comp.bbox.y1 = std::max(comp.bbox.y1, cy);
            const int d[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
            for (auto& dd : d) {
                int nx = cx + dd[0], ny = cy + dd[1];
                long long nk = cellKey(nx, ny);
                if (L.solid.count(nk) && !seen.count(nk)) { seen.insert(nk); q.push({nx, ny}); }
            }
        }
        L.components.push_back(comp);
    }

    for (auto& r : rects) {
        Platform p;
        p.r = r;
        p.component = compOf[cellKey(r.x0, r.y0)];
        p.grounded = r.y0 <= 0;
        p.supported = p.grounded;
        for (int x = r.x0; x <= r.x1 && !p.supported; ++x) if (L.isSolid(x, r.y0 - 1)) p.supported = true;
        L.platforms.push_back(p);
    }
    std::sort(L.platforms.begin(), L.platforms.end(), [](const Platform& a, const Platform& b) {
        return a.r.x0 != b.r.x0 ? a.r.x0 < b.r.x0 : a.r.y0 < b.r.y0;
    });
    return L;
}

std::string LayoutAnalyzer::describeScan(const std::vector<RawObject>& objects) {
    int solid = 0, hazard = 0, portal = 0, deco = 0, other = 0;
    for (auto& o : objects) {
        if (o.isDecoration) { ++deco; continue; }
        switch (classify(o)) {
            case Category::Solid: ++solid; break;
            case Category::Hazard: ++hazard; break;
            case Category::Portal: case Category::Orb: case Category::Pad: ++portal; break;
            case Category::Other: ++other; break;
        }
    }
    return "Scanned " + std::to_string(objects.size()) + " objects: " + std::to_string(solid) + " solid blocks, " +
           std::to_string(hazard) + " hazards, " + std::to_string(portal) + " portals/orbs/pads, " +
           std::to_string(deco) + " decoration, " + std::to_string(other) + " other.";
}

std::string LayoutAnalyzer::summaryJson(const Layout& L, size_t maxItems) {
    using json::Value;
    Value root = Value::object();
    Value b = Value::object();
    b.set("x0", Value::num(L.bounds.x0)).set("y0", Value::num(L.bounds.y0))
     .set("x1", Value::num(L.bounds.x1)).set("y1", Value::num(L.bounds.y1));
    root.set("units", Value::str("grid cells (1 cell = 1 block); row 0 is the ground"));
    root.set("bounds", b);
    root.set("object_count", Value::num(L.objectCount));

    Value plats = Value::array();
    for (size_t i = 0; i < L.platforms.size() && i < maxItems; ++i) {
        auto& p = L.platforms[i];
        plats.push(Value::object().set("x0", Value::num(p.r.x0)).set("y0", Value::num(p.r.y0))
                       .set("x1", Value::num(p.r.x1)).set("y1", Value::num(p.r.y1))
                       .set("grounded", Value::boolean(p.grounded)));
    }
    root.set("platforms", plats);
    root.set("platform_total", Value::num((double)L.platforms.size()));

    auto cells = [&](const std::vector<Marker>& v) {
        Value a = Value::array();
        for (size_t i = 0; i < v.size() && i < maxItems; ++i)
            a.push(Value::array().push(Value::num(v[i].cx)).push(Value::num(v[i].cy)));
        return a;
    };
    root.set("hazards", cells(L.hazards));
    root.set("portals", cells(L.portals));
    root.set("orbs", cells(L.orbs));
    root.set("pads", cells(L.pads));
    root.set("hazard_total", Value::num((double)L.hazards.size()));
    return json::dump(root);
}

}  // namespace autodeco
