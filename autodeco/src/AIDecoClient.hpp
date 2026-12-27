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

    // Uses the mod settings api-key and api-base-url; `model` is chosen by the caller (it may be a fallback). Calls `cb` on the main thread.
    void request(std::string const& prompt, std::string const& layoutSummaryJson, Style const& base,
                 std::vector<Style> const& library, std::string const& model, Callback cb);
    bool busy() const { return m_busy; }

private:
    geode::async::TaskHolder<geode::utils::web::WebResponse> m_task;
    Callback m_cb;
    Style m_base;
    std::vector<Style> m_library;
    bool m_busy = false;
};

}  // namespace autodeco
