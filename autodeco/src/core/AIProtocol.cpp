#include "AIProtocol.hpp"

#include <algorithm>
#include <cctype>
#include <stdexcept>

#include "DecoCatalog.hpp"

namespace autodeco {

namespace {
std::string joinQuoted(const std::vector<std::string>& v) {
    std::string s;
    for (size_t i = 0; i < v.size(); ++i) s += (i ? ", " : "") + ("\"" + v[i] + "\"");
    return s;
}
}  // namespace

static std::string learnedSection(const std::vector<std::string>& names) {
    if (names.empty()) return "";
    return "\n\nThe user has taught AutoDeco these styles by studying their own decorated levels: " + joinQuoted(names) +
           ". You may set \"base\" to one of them to build on how they decorate (their object choices and densities are kept; "
           "your palette and extra rules are applied on top).";
}

std::string AIProtocol::systemPrompt(const std::vector<std::string>& learnedNames) {
    return
        "You are a Geometry Dash level decorator. You are given a JSON summary of a level layout (platforms as grid "
        "rectangles, hazards, portals, orbs, pads; row 0 is the ground) and a style request. You do NOT write level "
        "data. You return ONE JSON object describing a colour palette and placement RULES; a generator executes the "
        "rules with hitbox-free decoration objects.\n\n"
        "Reply schema:\n{\n"
        "  \"name\": short style name,\n"
        "  \"base\": optional starting preset, one of \"neon\",\"minimal\",\"tech\",\n"
        "  \"palette\": { \"bg\",\"ground\",\"ground2\",\"line\",\"obj\",\"edge\",\"fill\",\"accent\",\"glow\",\"pillar\",\"bgdeco\" : \"#RRGGBB\" },\n"
        "  \"pulses\": boolean (beat-synced glow pulses), \"bpm\": 60-220,\n"
        "  \"keep_base_rules\": boolean (true = your rules are added to the base preset's, false = they replace them),\n"
        "  \"rules\": [ { \"kind\", \"where\", \"side\", \"color\", \"layer\", \"every\", \"scale\", \"chance\", \"jitter\", \"rotation\", \"row_min\", \"row_max\", \"variant\" } ]\n}\n\n"
        "Rule fields:\n"
        "- kind: one of " + joinQuoted(allKinds()) + ".\n"
        "- where: one of " + joinQuoted(whereValues()) + ". edge = exposed block faces; interior = fully enclosed block cells; "
        "pillar = support columns under floating platforms; hazard/portal/orb/pad/interactive = around those objects; "
        "background = scattered behind the level (use row_min/row_max for height); ground = along row 0.\n"
        "- side (edge only): all, top, bottom, left, right.\n"
        "- color: one of \"bg\",\"ground\",\"ground2\",\"line\",\"obj\",\"edge\",\"fill\",\"accent\",\"glow\",\"pillar\",\"bgdeco\" (palette slot).\n"
        "- layer: back, mid, front, top.\n"
        "- every: spacing in cells (1-60). scale: size of the object's longest side in cells (0.1-8). chance 0-1. jitter 0-6 cells.\n\n"
        "Deco handbook (what the object kinds are and how Geometry Dash creators use them):\n"
        "- outline: a hollow block frame; the classic way to give every block a crisp border. glow_square: soft bright square; "
        "put it slightly larger behind a block or hazard for a halo/glow. cap: thin strip for the top surface of platforms. "
        "chip/dot/spark: tiny rivets, stars, sparkles. square/piece/bar/slim: flat tiles and bars for fills, trim and rails.\n"
        "- link/rod/brick: structural parts for support columns and machinery. gear: cogs and wheels, the tech staple, best large "
        "and dim in the background or small as accents. arrow/thorn/wave/spikes_deco: ornament; use sparingly.\n"
        "- cloud/round_cloud: soft scenery for calm, light themes. circle: big soft discs for orbs, moons, portal halos.\n"
        "- Layering: back = large dark scenery, mid = pattern and structure, front = borders and highlights. Gameplay objects must "
        "always stay the most readable thing on screen. Fast or dense sections want calmer backgrounds.\n"
        "- Contrast: edges and hazards bright against the fill; background close to the bg colour. Glow only on a few key things.\n\n"
        "Design guidance: readable gameplay first. Keep high-contrast outlines/edges on solid blocks, keep the busy detail behind "
        "(layers back/mid), and keep background objects dark or low contrast relative to the gameplay layer. Use at most 12 rules. "
        "Choose a cohesive palette that matches the request. Return JSON only." + learnedSection(learnedNames);
}

std::string AIProtocol::requestBody(const std::string& userPrompt, const std::string& layoutSummaryJson,
                                    const std::vector<std::string>& learnedNames) {
    using json::Value;
    std::string user = "Style request: " + (userPrompt.empty() ? std::string("surprise me with a cohesive look") : userPrompt) +
                       "\n\nLayout summary:\n" + layoutSummaryJson;
    Value sys = Value::object();
    sys.set("parts", Value::array().push(Value::object().set("text", Value::str(systemPrompt(learnedNames)))));
    Value content = Value::object();
    content.set("role", Value::str("user"));
    content.set("parts", Value::array().push(Value::object().set("text", Value::str(user))));
    Value gen = Value::object();
    gen.set("temperature", Value::num(0.8));
    gen.set("responseMimeType", Value::str("application/json"));
    Value body = Value::object();
    body.set("systemInstruction", sys);
    body.set("contents", Value::array().push(content));
    body.set("generationConfig", gen);
    return json::dump(body);
}

std::string AIProtocol::endpointFor(const std::string& baseUrl, const std::string& model) {
    std::string m;
    for (char c : model) if (std::isalnum((unsigned char)c) || c == '-' || c == '.' || c == '_') m += c;
    std::string b = baseUrl;
    while (!b.empty() && b.back() == '/') b.pop_back();
    return b + "/models/" + m + ":generateContent";
}

bool AIProtocol::isRetryable(int code) {
    return code <= 0 || code == 429 || code == 500 || code == 502 || code == 503 || code == 504;
}

std::vector<std::string> AIProtocol::modelChain(const std::string& configured, bool fallback) {
    std::vector<std::string> c{configured.empty() ? std::string("gemini-flash-latest") : configured};
    if (fallback) {
        for (const char* m : {"gemini-flash-lite-latest", "gemini-2.5-flash-lite"})
            if (std::find(c.begin(), c.end(), std::string(m)) == c.end()) c.push_back(m);
    }
    return c;
}
int AIProtocol::maxAttempts(const std::vector<std::string>& chain) { return (int)chain.size() * 2; }
const std::string& AIProtocol::modelForAttempt(const std::vector<std::string>& chain, int attempt) {
    size_t i = (size_t)(attempt < 0 ? 0 : attempt / 2);
    return chain[i < chain.size() ? i : chain.size() - 1];
}

int AIProtocol::retryDelaySeconds(int attempt) {
    static const int d[] = {3, 8, 15};
    return d[attempt < 0 ? 0 : attempt > 2 ? 2 : attempt];
}

std::string AIProtocol::describeError(int code, const std::string& body) {
    std::string msg;
    try {
        auto j = json::parse(body);
        if (auto e = j.get("error")) msg = e->getStr("message");
    } catch (...) {}
    const char* hint = code == 400 ? " (check the API key and model name)"
                     : code == 403 ? " (key rejected or not allowed for this model)"
                     : code == 404 ? " (unknown model name or endpoint)"
                     : code == 429 ? " (rate limit; wait a minute or pick another model)"
                     : (code == 500 || code == 502 || code == 503 || code == 504) ? " (the model is overloaded; try again or pick a lighter model)" : "";
    return "HTTP " + std::to_string(code) + ": " + msg + hint;
}

Style AIProtocol::parseResponse(const std::string& body, const Style& base, const std::vector<Style>* library) {
    auto j = json::parse(body);
    const json::Value* cands = j.get("candidates");
    if (!cands || cands->type != json::Value::Arr || cands->a.empty()) {
        throw std::runtime_error(j.get("promptFeedback") ? "the model blocked the request" : "the model returned no candidates");
    }
    const json::Value* content = cands->a[0].get("content");
    const json::Value* parts = content ? content->get("parts") : nullptr;
    std::string text;
    if (parts && parts->type == json::Value::Arr) {
        for (auto& p : parts->a) {
            auto th = p.get("thought");
            if (th && th->type == json::Value::Bool && th->b) continue;
            text += p.getStr("text");
        }
    }
    if (text.empty()) throw std::runtime_error("the model returned an empty reply");
    return styleFromJson(json::parseLoose(text), base, library);
}

}  // namespace autodeco
