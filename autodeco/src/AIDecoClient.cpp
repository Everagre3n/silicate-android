#include "AIDecoClient.hpp"

#include <Geode/Geode.hpp>

#include <chrono>

#include "core/AIProtocol.hpp"

using namespace geode::prelude;

namespace autodeco {

void AIDecoClient::request(std::string const& prompt, std::string const& layoutSummaryJson, Style const& base, std::vector<Style> const& library, std::string const& model, Callback cb) {
    auto* mod = Mod::get();
    std::string key = mod->getSettingValue<std::string>("api-key");
    std::string baseUrl = mod->getSettingValue<std::string>("api-base-url");
    if (key.empty()) return cb(false, base, "No API key. Add your Gemini key in AutoDeco's mod settings.", 400);
    if (model.empty()) return cb(false, base, "No model set in AutoDeco's mod settings.", 400);
    if (m_busy) return cb(false, base, "A request is already running.", 400);

    m_cb = std::move(cb);
    m_base = base;
    m_library = library;
    m_busy = true;

    std::vector<std::string> learnedNames;
    for (auto& s : library) if (s.learned) learnedNames.push_back(s.name);

    web::WebRequest req;
    req.header("x-goog-api-key", key);
    req.header("Content-Type", "application/json");
    req.bodyString(AIProtocol::requestBody(prompt, layoutSummaryJson, learnedNames));
    req.timeout(asp::Duration::fromSecs(90));

    m_task.spawn(req.post(AIProtocol::endpointFor(baseUrl, model)), [this](web::WebResponse res) {
        m_busy = false;
        auto cbk = std::move(m_cb);
        if (!res.ok()) {
            std::string msg = res.code() > 0 ? AIProtocol::describeError(res.code(), res.string().unwrapOr(""))
                                             : "Network error - check your connection.";
            return cbk(false, m_base, msg, res.code());
        }
        try {
            cbk(true, AIProtocol::parseResponse(res.string().unwrapOr(""), m_base, &m_library), "", res.code());
        } catch (std::exception const& e) {
            cbk(false, m_base, std::string("Could not use the model's reply: ") + e.what(), 400);  // bad reply: not retried
        }
    });
}

}  // namespace autodeco
