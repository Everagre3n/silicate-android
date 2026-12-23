// Sends the prompt plus a layout summary to the configured LLM endpoint (Gemini generateContent by default)
// and hands back a parsed Style. Networking only; prompt/parse logic lives in core/AIProtocol.
#pragma once
#include <functional>
#include <string>

#include <Geode/utils/async.hpp>
#include <Geode/utils/web.hpp>

#include "core/Style.hpp"

namespace autodeco {

class AIDecoClient {
public:
    using Callback = std::function<void(bool ok, Style style, std::string error, int httpCode)>;  // httpCode: 0 = no response

    // Uses the mod settings: api-key, model, api-base-url. Calls `cb` on the main thread.
    void request(std::string const& prompt, std::string const& layoutSummaryJson, Style const& base, Callback cb);
    bool busy() const { return m_busy; }

private:
    geode::async::TaskHolder<geode::utils::web::WebResponse> m_task;
    Callback m_cb;
    Style m_base;
    bool m_busy = false;
};

}  // namespace autodeco
