// Native tests for the dependency-free AutoDeco core (analyzer, generator, styles, AI protocol).
#include <cmath>
#include <cstdio>
#include <set>
#include <unordered_set>

#include "../src/core/AIProtocol.hpp"
#include "../src/core/DecoCatalog.hpp"
#include "../src/core/DecoGenerator.hpp"
#include "../src/core/LayoutAnalyzer.hpp"
#include "../src/core/StyleLearner.hpp"

using namespace autodeco;

static int failures = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #c); ++failures; } } while (0)

static void block(std::vector<RawObject>& v, int cx, int cy) {
    RawObject o; o.id = 1; o.x = cx * 30 + 15; o.y = cy * 30 + 15; o.isSolid = true; v.push_back(o);
}
static void put(std::vector<RawObject>& v, int id, int cx, int cy) {
    RawObject o; o.id = id; o.x = cx * 30 + 15; o.y = cy * 30 + 15; v.push_back(o);
}

static std::vector<RawObject> sampleLevel() {
    std::vector<RawObject> v;
    for (int x = 5; x <= 12; ++x) for (int y = 0; y <= 2; ++y) block(v, x, y);        // grounded 8x3 tower block
    for (int x = 20; x <= 25; ++x) for (int y = 4; y <= 5; ++y) block(v, x, y);       // floating 6x2 platform
    block(v, 30, 0);                                                                  // lone block
    put(v, 8, 15, 0); put(v, 8, 16, 0);                                               // spikes
    put(v, 88, 18, 3);                                                                // saw
    put(v, 13, 3, 3);                                                                 // ship portal
    put(v, 36, 17, 2);                                                                // orb
    put(v, 35, 19, 0);                                                                // pad
    return v;
}

int main() {
    Layout L = LayoutAnalyzer::analyze(sampleLevel());

    // classification
    CHECK(LayoutAnalyzer::classify({8, 0, 0}) == Category::Hazard);
    CHECK(LayoutAnalyzer::classify({88, 0, 0}) == Category::Hazard);
    CHECK(LayoutAnalyzer::classify({13, 0, 0}) == Category::Portal);
    CHECK(LayoutAnalyzer::classify({36, 0, 0}) == Category::Orb);
    CHECK(LayoutAnalyzer::classify({35, 0, 0}) == Category::Pad);
    RawObject solid; solid.id = 1; solid.isSolid = true;
    CHECK(LayoutAnalyzer::classify(solid) == Category::Solid);
    RawObject deco = solid; deco.isDecoration = true;
    CHECK(LayoutAnalyzer::classify(deco) == Category::Other);

    CHECK(L.hazards.size() == 3 && L.portals.size() == 1 && L.orbs.size() == 1 && L.pads.size() == 1);

    // platforms merge into rectangles and components
    CHECK(L.components.size() == 3);
    CHECK(L.platforms.size() == 3);
    bool tower = false, floating = false, lone = false;
    for (auto& p : L.platforms) {
        if (p.r.x0 == 5 && p.r.x1 == 12 && p.r.y0 == 0 && p.r.y1 == 2) tower = p.grounded && p.supported;
        if (p.r.x0 == 20 && p.r.x1 == 25 && p.r.y0 == 4 && p.r.y1 == 5) floating = !p.grounded && !p.supported;
        if (p.r.x0 == 30 && p.r.y0 == 0) lone = true;
    }
    CHECK(tower && floating && lone);

    // L-shaped region splits into two rectangles but stays one component
    std::vector<RawObject> lshape;
    for (int x = 0; x < 4; ++x) block(lshape, x, 0);
    for (int y = 1; y < 4; ++y) block(lshape, 0, y);
    Layout LL = LayoutAnalyzer::analyze(lshape);
    CHECK(LL.components.size() == 1 && LL.components[0].cells == 7);
    CHECK(LL.platforms.size() == 2);

    // negative coordinates and empty input
    std::vector<RawObject> neg; block(neg, -3, 0); block(neg, -2, 0);
    Layout LN = LayoutAnalyzer::analyze(neg);
    CHECK(LN.platforms.size() == 1 && LN.platforms[0].r.x0 == -3 && LN.platforms[0].r.x1 == -2);
    CHECK(LayoutAnalyzer::analyze({}).empty());

    // generator: every preset produces valid, deterministic, catalogued output
    for (auto& name : Styles::presetNames()) {
        DecoPlan a = DecoGenerator::generatePreset(L, name, 42), b = DecoGenerator::generatePreset(L, name, 42);
        CHECK(!a.objects.empty());
        CHECK(a.objects.size() == b.objects.size());
        for (size_t i = 0; i < a.objects.size(); ++i) CHECK(a.objects[i].id == b.objects[i].id && a.objects[i].x == b.objects[i].x);
        std::set<int> valid;
        for (auto& k : allKinds()) for (auto& v : *decoVariants(k)) valid.insert(v.id);
        for (auto& p : a.objects) {
            CHECK(valid.count(p.id));  // never emits an ID outside the APK-verified catalogue
            CHECK(p.scale > 0 && p.scale < 20);
            CHECK(p.zLayer <= Z::B1);
        }
        CHECK(a.colors.size() == 11);
        CHECK(a.triggers.size() >= 11);
        CHECK(DecoGenerator::generatePreset(L, name, 43).objects.size() > 0);
    }
    // neon pulses, others do not
    auto pulses = [](const DecoPlan& p) { int n = 0; for (auto& t : p.triggers) n += t.type == TriggerPlacement::Pulse; return n; };
    CHECK(pulses(DecoGenerator::generatePreset(L, "neon", 1)) > 0);
    CHECK(pulses(DecoGenerator::generatePreset(L, "tech", 1)) == 0);

    // pillars exist only under the floating platform's columns, never inside solids
    {
        Style s = Styles::preset("minimal");
        s.rules.clear();
        Rule r; r.kind = "slim"; r.where = "pillar"; r.every = 2; s.rules.push_back(r);
        DecoPlan p = DecoGenerator::generate(L, s, 1);
        CHECK(!p.objects.empty());
        for (auto& o : p.objects) {
            CHECK(o.x >= 20 * 30 && o.x <= 26 * 30);
            CHECK(o.y < 4 * 30);
        }
    }
    // edge rule never decorates the interior of the tower
    {
        Style s = Styles::preset("neon");
        s.rules.clear();
        Rule r; r.kind = "outline"; r.where = "edge"; s.rules.push_back(r);
        DecoPlan p = DecoGenerator::generate(L, s, 1);
        for (auto& o : p.objects) {
            int x = (int)(o.x / 30), y = (int)(o.y / 30);
            CHECK(!(x >= 6 && x <= 11 && y == 1));  // the enclosed middle row of the tower
        }
    }
    // runtime decoration filter: ids the game says are solid are never emitted
    {
        std::unordered_set<int> ok;
        for (auto id : allCatalogIds()) if (!(id >= 69 && id <= 74) && !(id >= 207 && id <= 249)) ok.insert(id);  // pretend outlines/glow squares are solid
        DecoPlan f = DecoGenerator::generate(L, Styles::preset("neon"), 5, &ok);
        CHECK(!f.objects.empty() && f.skippedRules > 0);
        for (auto& p : f.objects) CHECK(ok.count(p.id));
        std::unordered_set<int> none;
        DecoPlan e = DecoGenerator::generate(L, Styles::preset("neon"), 5, &none);
        CHECK(e.objects.empty() && e.skippedRules == (int)Styles::preset("neon").rules.size());
        CHECK(DecoGenerator::generate(L, Styles::preset("neon"), 5, nullptr).skippedRules == 0);
        CHECK(allCatalogIds().size() > 60);
    }
    // scan report
    {
        std::vector<RawObject> v = sampleLevel();
        RawObject d; d.id = 236; d.isDecoration = true; v.push_back(d);
        std::string r = LayoutAnalyzer::describeScan(v);
        CHECK(r.find("1 decoration") != std::string::npos && r.find("hazards") != std::string::npos);
        CHECK(LayoutAnalyzer::describeScan({}).find("Scanned 0 objects") == 0);
    }
    // object cap
    {
        std::vector<RawObject> big;
        for (int x = 0; x < 120; ++x) for (int y = 0; y < 60; ++y) block(big, x, y);
        Layout LB = LayoutAnalyzer::analyze(big);
        Style dense = Styles::preset("tech");
        dense.rules.clear();
        Rule r; r.kind = "square"; r.where = "interior"; dense.rules.push_back(r);  // ~6,900 interior cells
        DecoPlan p = DecoGenerator::generate(LB, dense, 5);
        CHECK((int)p.objects.size() == MAX_DECO_OBJECTS && p.truncated);
        CHECK((int)DecoGenerator::generatePreset(LB, "tech", 5).objects.size() <= MAX_DECO_OBJECTS);
    }

    // AI protocol
    CHECK(json::parse(AIProtocol::requestBody("neon city", LayoutAnalyzer::summaryJson(L))).get("contents") != nullptr);
    std::string summary = LayoutAnalyzer::summaryJson(L);
    CHECK(json::parse(summary).get("platforms")->a.size() == 3);
    std::string reply = R"({"candidates":[{"content":{"parts":[{"text":"```json\n{\"name\":\"Ocean\",\"base\":\"minimal\",
      \"palette\":{\"bg\":\"#001133\",\"accent\":[255,0,0],\"glow\":\"nope\"},\"pulses\":true,\"bpm\":9999,
      \"rules\":[{\"kind\":\"gear\",\"where\":\"background\",\"scale\":99,\"color\":\"bogus\"},{\"kind\":\"nuke\",\"where\":\"edge\"},{\"kind\":\"cloud\",\"where\":\"nowhere\"}]}\n```"}]}}]})";
    Style ai = AIProtocol::parseResponse(reply, Styles::preset("neon"));
    CHECK(ai.name == "Ocean");
    CHECK(ai.palette.bg == RGB({{0, 17, 51}}) && ai.palette.accent == RGB({{255, 0, 0}}));
    CHECK(ai.palette.glow == Styles::preset("minimal").palette.glow);  // bad colour ignored
    CHECK(ai.bpm == 220 && ai.pulses);
    CHECK(ai.rules.size() == Styles::preset("minimal").rules.size() + 1);  // only the valid rule was added
    CHECK(ai.rules.back().scale == 8.0 && ai.rules.back().color == "accent");
    bool threw = false;
    try { AIProtocol::parseResponse(R"({"candidates":[]})", ai); } catch (const std::exception&) { threw = true; }
    CHECK(threw);
    CHECK(AIProtocol::isRetryable(503) && AIProtocol::isRetryable(429) && AIProtocol::isRetryable(0));
    CHECK(!AIProtocol::isRetryable(400) && !AIProtocol::isRetryable(401) && !AIProtocol::isRetryable(404));
    CHECK(AIProtocol::retryDelaySeconds(0) == 3 && AIProtocol::retryDelaySeconds(2) == 15 && AIProtocol::retryDelaySeconds(7) == 15);
    {
        auto ch = AIProtocol::modelChain("gemini-flash-latest", true);
        CHECK(ch.size() == 3 && AIProtocol::maxAttempts(ch) == 6);
        CHECK(AIProtocol::modelForAttempt(ch, 1) == ch[0] && AIProtocol::modelForAttempt(ch, 2) == ch[1] && AIProtocol::modelForAttempt(ch, 99) == ch[2]);
        CHECK(AIProtocol::modelChain("x", false).size() == 1 && AIProtocol::modelChain("gemini-flash-lite-latest", true).size() == 2);
    }
    CHECK(AIProtocol::describeError(503, "{}").find("overloaded") != std::string::npos);
    CHECK(AIProtocol::describeError(429, R"({"error":{"message":"quota"}})").find("rate limit") != std::string::npos);
    CHECK(AIProtocol::endpointFor("https://x.test/v1beta/", "gemini/../flash").find('/', 24) == std::string::npos ||
          AIProtocol::endpointFor("https://x.test/v1beta/", "a b").find("models/ab:") != std::string::npos);

    // ---- learning: study a decorated level, then reuse what was learned
    {
        std::vector<RawObject> studied;  // a bigger gameplay level, so every kind of relationship has examples
        for (int x = 0; x < 90; ++x) for (int y = 0; y < 4; ++y) block(studied, x, y);
        for (int x = 20; x <= 30; ++x) for (int y = 8; y <= 9; ++y) block(studied, x, y);
        for (int x = 50; x <= 60; ++x) for (int y = 7; y <= 8; ++y) block(studied, x, y);
        for (int x = 10; x < 80; x += 7) put(studied, 8, x, 4);
        put(studied, 13, 2, 6); put(studied, 36, 40, 6); put(studied, 35, 45, 4);
        Layout LS = LayoutAnalyzer::analyze(studied);
        Style src = Styles::preset("tech");  // like a human: background pieces reuse the same few objects
        for (auto& r : src.rules) if (r.where == "background") r.variant = 0;
        DecoPlan made = DecoGenerator::generate(LS, src, 7);
        for (auto& p : made.objects) {
            RawObject d; d.id = p.id; d.x = p.x; d.y = p.y; d.scale = p.scale; d.rotation = p.rotation;
            d.zLayer = p.zLayer; d.isDecoration = true;
            studied.push_back(d);
        }
        LearnResult lr = StyleLearner::learn(studied, Styles::preset("tech").palette, "my tech");
        CHECK(lr.ok() && lr.style.learned && lr.style.name == "my tech");
        CHECK(lr.decorations == (int)made.objects.size());
        CHECK(lr.rules > 0 && lr.rules <= 14);
        std::set<int> usedIds;
        for (auto& p : made.objects) usedIds.insert(p.id);
        std::set<std::string> wheres;
        for (auto& r : lr.style.rules) {
            CHECK(r.objectId > 0 && usedIds.count(r.objectId));  // only objects that were actually seen
            CHECK(r.chance > 0 && r.chance <= 1.0 && r.scale > 0);
            wheres.insert(r.where);
        }
        CHECK(wheres.count("edge") && wheres.count("interior") && wheres.count("pillar") && wheres.count("background"));
        CHECK(lr.summary.find("learned") != std::string::npos);

        // reuse on a different, larger layout: only learned objects appear, and there is plenty of them
        std::vector<RawObject> other;
        for (int x = 0; x < 30; ++x) for (int y = 0; y < 4; ++y) block(other, x, y);
        for (int x = 40; x < 52; ++x) for (int y = 5; y < 7; ++y) block(other, x, y);
        put(other, 8, 33, 0); put(other, 8, 34, 0);
        Layout L2 = LayoutAnalyzer::analyze(other);
        DecoPlan reused = DecoGenerator::generate(L2, lr.style, 3);
        CHECK(reused.objects.size() > 20);
        for (auto& p : reused.objects) CHECK(usedIds.count(p.id));
        CHECK(DecoGenerator::generate(L2, lr.style, 3).objects.size() == reused.objects.size());  // deterministic

        // persistence round trip
        Style back = styleFromStoredJson(json::parse(json::dump(styleToJson(lr.style))));
        CHECK(back.learned && back.name == lr.style.name && back.rules.size() == lr.style.rules.size());
        for (size_t i = 0; i < back.rules.size(); ++i) {
            CHECK(back.rules[i].objectId == lr.style.rules[i].objectId && back.rules[i].where == lr.style.rules[i].where);
            CHECK(std::fabs(back.rules[i].scale - lr.style.rules[i].scale) < 1e-6 && std::fabs(back.rules[i].dx - lr.style.rules[i].dx) < 1e-6);
        }
        CHECK(back.palette.accent == lr.style.palette.accent);

        // merging pools examples
        Style twice = StyleLearner::merge(lr.style, lr.style);
        CHECK(twice.rules.size() == lr.style.rules.size());
        for (size_t i = 0; i < twice.rules.size(); ++i) {
            CHECK(twice.rules[i].support == 2 * lr.style.rules[i].support);
            CHECK(twice.rules[i].chance <= 1.0 && std::fabs(twice.rules[i].chance - lr.style.rules[i].chance) < 1e-9);
        }

        // not enough to learn from / nothing to relate it to
        std::vector<RawObject> few = sampleLevel();
        for (int i = 0; i < 5; ++i) { RawObject d; d.id = 236; d.x = 100 + i; d.y = 200; d.isDecoration = true; few.push_back(d); }
        CHECK(!StyleLearner::learn(few, Styles::preset("neon").palette, "x").ok());
        std::vector<RawObject> floatingOnly;
        for (int i = 0; i < 30; ++i) { RawObject d; d.id = 236; d.x = i * 40; d.y = 200; d.isDecoration = true; floatingOnly.push_back(d); }
        CHECK(!StyleLearner::learn(floatingOnly, Styles::preset("neon").palette, "x").ok());

        // stored styles from disk can't smuggle in bad numbers or unknown wheres
        auto evil = json::parse(R"({"name":"evil","rules":[{"object_id":99999999,"where":"edge","scale":9999,"chance":50,"dx":999},{"object_id":5,"where":"nowhere"},"junk"]})");
        Style ev = styleFromStoredJson(evil);
        CHECK(ev.rules.size() == 1 && ev.rules[0].objectId == 100000 && ev.rules[0].scale == 20.0 && ev.rules[0].chance == 1.0 && ev.rules[0].dx == 8.0);
    }

    // AI handbook + learned styles as bases
    {
        std::string sp = AIProtocol::systemPrompt({"my tech", "forest run"});
        CHECK(sp.find("Deco handbook") != std::string::npos && sp.find("gear") != std::string::npos);
        CHECK(sp.find("\"my tech\"") != std::string::npos && AIProtocol::systemPrompt().find("taught AutoDeco") == std::string::npos);
        Style lib; lib.name = "my tech"; lib.learned = true; lib.palette = Styles::preset("tech").palette;
        Rule lr; lr.kind = "learned"; lr.objectId = 85; lr.where = "edge"; lib.rules.push_back(lr);
        std::vector<Style> library{lib};
        std::string reply2 = R"({"candidates":[{"content":{"parts":[{"text":"{\"base\":\"my tech\",\"palette\":{\"bg\":\"#101010\"},\"rules\":[{\"kind\":\"cloud\",\"where\":\"background\"}]}"}]}}]})";
        Style fromLib = AIProtocol::parseResponse(reply2, Styles::preset("neon"), &library);
        CHECK(fromLib.rules.size() == 2 && fromLib.rules[0].objectId == 85 && fromLib.rules[1].kind == "cloud");
        CHECK(fromLib.palette.bg == RGB({{16, 16, 16}}) && fromLib.palette.accent == lib.palette.accent);
        Style noLib = AIProtocol::parseResponse(reply2, Styles::preset("neon"), nullptr);  // unknown base -> falls back
        CHECK(noLib.rules.size() == Styles::preset("neon").rules.size() + 1);
        CHECK(json::parse(AIProtocol::requestBody("x", "{}", {"my tech"})).get("systemInstruction") != nullptr);
    }

    std::printf(failures ? "%d FAILED\n" : "all ok\n", failures);
    return failures != 0;
}
