#include "Claude.h"

#include "TextFile.h"

#include <sys/wait.h>

#include <cctype>
#include <cstdio>
#include <memory>
#include <stdexcept>

using json = nlohmann::json;

namespace
{
// Makes a text safe as one argument in a shell command.
std::string quote(const std::string& text)
{
    std::string result = "'";
    for (const char character : text)
    {
        result += character == '\'' ? std::string("'\\''")
                                    : std::string(1, character);
    }
    return result + "'";
}

// Control characters could change what the terminal shows, so that you would
// approve something else than what is saved. This removes them from all texts.
bool removeControlCharacters(int, json::parse_event_t, json& value)
{
    if (value.is_string())
    {
        for (char& character : value.get_ref<std::string&>())
        {
            if (std::iscntrl(static_cast<unsigned char>(character)) &&
                character != '\n')
            {
                character = ' ';
            }
        }
    }
    return true;
}
}

json askClaude(
    const std::string& systemPrompt,
    const std::string& message,
    const json& schema)
{
    const json config =
        json::parse(readTextFile("config/config.json")).at("llm");

    // The message contains text from the internet. It goes to the program as a
    // file, never as part of the command, so nothing in it can run as a command.
    // tmpfile() deletes the file automatically.
    const std::unique_ptr<std::FILE, int (*)(std::FILE*)> input(
        std::tmpfile(), std::fclose);
    if (!input || std::fputs(message.c_str(), input.get()) < 0 ||
        std::fflush(input.get()) != 0)
    {
        throw std::runtime_error("Die Anfrage konnte nicht vorbereitet werden.");
    }

    // Claude Code is an agent itself. The options switch that off (no tools,
    // MCP servers, CLAUDE.md or stored conversation), so that it only answers
    // and our program stays in control.
    // "env -u" removes API keys, because they would be billed instead of the
    // subscription.
    const std::string command =
        "PATH=\"$PATH:$HOME/.local/bin\" timeout --foreground 10m "
        "env -u ANTHROPIC_API_KEY -u ANTHROPIC_AUTH_TOKEN "
        "claude -p --output-format json --tools '' --strict-mcp-config "
        "--safe-mode --no-session-persistence"
        " --model " + quote(config.at("model")) +
        " --effort " + quote(config.at("effort")) +
        " --system-prompt " + quote(systemPrompt) +
        " --json-schema " + quote(schema.dump()) +
        " < /dev/fd/" + std::to_string(fileno(input.get()));

    std::FILE* program = popen(command.c_str(), "r");
    if (program == nullptr)
    {
        throw std::runtime_error("Es konnte kein Prozess gestartet werden.");
    }
    std::string output;
    char buffer[4096];
    while (const size_t count = std::fread(buffer, 1, sizeof(buffer), program))
    {
        output.append(buffer, count);
    }

    const int status = pclose(program);
    const int exitCode = WIFEXITED(status) ? WEXITSTATUS(status) : -1;
    if (exitCode == 124)
    {
        throw std::runtime_error("Claude Code hat nicht rechtzeitig geantwortet.");
    }
    if (exitCode == 127)
    {
        throw std::runtime_error(
            "Claude Code (\"claude\") wurde weder über PATH noch in "
            "~/.local/bin gefunden.");
    }

    // Errors such as a missing sign-in also arrive as JSON.
    const json answer = json::parse(output, removeControlCharacters, false);
    if (!answer.is_object() || exitCode != 0 ||
        answer.value("is_error", false) || !answer.contains("structured_output"))
    {
        throw std::runtime_error(
            "Claude Code hat keine brauchbare Antwort geliefert (Exit-Code " +
            std::to_string(exitCode) + "): " + output.substr(0, 500));
    }
    return answer["structured_output"];
}
