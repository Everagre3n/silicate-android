// The model-facing half of the AI integration: prompt, request body, reply parsing, error text.
// No networking here (AIDecoClient does that), so it is natively testable.
#pragma once
#include <string>
#include <vector>

#include "Style.hpp"

namespace autodeco {

constexpr int MAX_RETRIES = 3;

struct AIProtocol {
    // Transient failures worth retrying: network drop (code <= 0), rate limit, Gemini overload/outage.
    static bool isRetryable(int httpCode);
    // Two attempts per model, then the next lighter model; the configured model always goes first.
    static std::vector<std::string> modelChain(const std::string& configured, bool fallback);
    static int maxAttempts(const std::vector<std::string>& chain);
    static const std::string& modelForAttempt(const std::vector<std::string>& chain, int attempt);
    // Seconds to wait before retry number `attempt` (0-based): 3, 8, 15.
    static int retryDelaySeconds(int attempt);
    // `learnedNames`: styles the user has taught AutoDeco; the model may name one as "base".
    static std::string systemPrompt(const std::vector<std::string>& learnedNames = {});
    // userPrompt + layout summary -> request JSON for POST .../models/{model}:generateContent
    static std::string requestBody(const std::string& userPrompt, const std::string& layoutSummaryJson,
                                   const std::vector<std::string>& learnedNames = {});
    static std::string endpointFor(const std::string& baseUrl, const std::string& model);
    static std::string describeError(int httpCode, const std::string& body);
    // Throws std::runtime_error with a readable message.
    static Style parseResponse(const std::string& responseBody, const Style& base, const std::vector<Style>* library = nullptr);
};

}  // namespace autodeco
