#pragma once

#include <string>

#include <nlohmann/json.hpp>

// Asks Claude through the installed Claude Code program ("claude -p"), which
// uses your subscription. The answer is JSON that follows the schema.
// Throws std::runtime_error if no usable answer arrives.
nlohmann::json askClaude(
    const std::string& systemPrompt,
    const std::string& message,
    const nlohmann::json& schema);
