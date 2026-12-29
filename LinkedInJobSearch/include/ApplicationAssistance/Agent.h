#pragma once

#include <functional>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

// One C++ function that the model may ask for. The model only sees the first
// three fields. "run" stays in our program.
struct Tool
{
    std::string name;
    std::string description;     // What it does and when to use it.
    nlohmann::json inputSchema;  // Which inputs it needs (JSON Schema).

    // Returns text for the model. Throws an exception if it fails.
    std::function<std::string(const nlohmann::json& input)> run;
};

// The agent: asks the model for the next step, runs it, shows the model the
// result, and repeats until the model gives a final answer.
// maxToolRuns stops an agent that would otherwise go on forever.
std::string runAgent(
    const std::string& task, const std::vector<Tool>& tools, int maxToolRuns);
