// The model-facing half of the AI integration: prompt, request body, reply parsing, error text.
// No networking here (AIDecoClient does that), so it is natively testable.
#pragma once
#include <string>

#include "Style.hpp"

namespace autodeco {

struct AIProtocol {
    static std::string systemPrompt();
    // userPrompt + layout summary -> request JSON for POST .../models/{model}:generateContent
    static std::string requestBody(const std::string& userPrompt, const std::string& layoutSummaryJson);
    static std::string endpointFor(const std::string& baseUrl, const std::string& model);
    static std::string describeError(int httpCode, const std::string& body);
    // Throws std::runtime_error with a readable message.
    static Style parseResponse(const std::string& responseBody, const Style& base);
};

}  // namespace autodeco
