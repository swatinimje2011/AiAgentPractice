#include "SaveLetter.h"

#include "TextFile.h"

#include <cstdlib>
#include <ctime>
#include <filesystem>
#include <iostream>

using json = nlohmann::json;
namespace fs = std::filesystem;

namespace
{
// More text does not fit on the page.
constexpr size_t maxLetterBytes = 2300;

const std::string tempFolder = "MotivationSchreiben/temp/";
const std::string finalPdf = "Final/Motivationsschreiben.pdf";

std::string today()
{
    const std::time_t now = std::time(nullptr);
    char text[16];
    std::strftime(text, sizeof(text), "%d.%m.%Y", std::localtime(&now));
    return text;
}

// Some characters are commands in LaTeX. "C#" must be written as "C\#".
// This also means that the model can never insert LaTeX commands.
std::string escapeLatex(const std::string& text)
{
    std::string result;
    for (const char character : text)
    {
        switch (character)
        {
            case '\\': result += "\\textbackslash{}"; break;
            case '~': result += "\\textasciitilde{}"; break;
            case '^': result += "\\textasciicircum{}"; break;
            case '\n': case '\r': case '\t': result += ' '; break;
            case '#': case '$': case '%': case '&': case '_':
            case '{': case '}': result += '\\'; [[fallthrough]];
            default: result += character;
        }
    }
    return result;
}

// The changing parts of the draft are found by the fixed text around them.
void replaceBetween(
    std::string& tex, const std::string& before, const std::string& after,
    const std::string& newText)
{
    const size_t found = tex.find(before);
    const size_t start = found + before.size();
    const size_t end =
        found == std::string::npos ? found : tex.find(after, start);
    if (end == std::string::npos)
    {
        throw std::runtime_error(
            "The draft has changed: \"" + before + "\" was not found.");
    }
    tex.replace(start, end - start, newText);
}

// Puts the new text into the draft. The layout stays as it is.
std::string fillDraft(const json& letter)
{
    std::string body = "    " + escapeLatex(letter.at("salutation")) + "\\par\n";
    std::string space = "17pt";
    for (const std::string paragraph : letter.at("paragraphs"))
    {
        body += "\n    \\vspace{" + space + "}\n    " +
                escapeLatex(paragraph) + "\\par\n";
        space = "12pt";
    }

    std::string tex = readTextFile(letterDraftFile);
    replaceBetween(tex, "Aschaffenburg, ", "\\end{flushright}", today());
    replaceBetween(tex, "LetterSpace=1.5}", "}\n",
                   escapeLatex(letter.at("subject")));
    replaceBetween(tex, "\\raggedright\n",
                   "\n    \\vspace{26pt}\n    Mit freundlichen", body);
    // The letter is built in temp/, but the images are one folder above.
    replaceBetween(tex, "\\begin{document}", "\n",
                   "\\graphicspath{{./}{../}}");
    return tex;
}

void showLetter(const json& letter)
{
    std::cout << "\n----------------------------------------\n"
              << letter.at("subject").get<std::string>() << "\n\n"
              << letter.at("salutation").get<std::string>() << '\n';
    for (const std::string paragraph : letter.at("paragraphs"))
    {
        std::cout << '\n' << paragraph << '\n';
    }
    std::cout << "----------------------------------------\n"
                 "Nicht durch den Lebenslauf belegt:\n";
    for (const std::string point : letter.at("open_points"))
    {
        std::cout << "- " << point << '\n';
    }
}

std::string askUser()
{
    std::cout << "\nSpeichern ersetzt den Inhalt von " << tempFolder << " und "
              << finalPdf << ".\nj = speichern, n = abbrechen, oder schreibe, "
              << "was anders werden soll: " << std::flush;

    std::string answer;
    while (answer.empty())
    {
        if (!std::getline(std::cin, answer))
        {
            return "n";
        }
    }
    return answer;
}

// Follows workflow 2 of PROJECT_INSTRUCTIONS.md.
void buildPdf(const std::string& tex)
{
    fs::remove_all(tempFolder);
    fs::create_directories(tempFolder);
    std::ofstream(tempFolder + "Motivationsschreiben.tex") << tex;

    // This command is fixed: no text from the model is part of it.
    const int status = std::system(
        "cd MotivationSchreiben/temp && xelatex -interaction=nonstopmode "
        "-halt-on-error -no-shell-escape Motivationsschreiben.tex "
        "< /dev/null > /dev/null");
    if (status != 0)
    {
        throw std::runtime_error(
            "xelatex failed. Do not try again. Tell the user to look at " +
            tempFolder + "Motivationsschreiben.log.");
    }

    // LaTeX only warns when text runs over the end of the page.
    const std::string log = readTextFile(tempFolder + "Motivationsschreiben.log");
    if (log.find("Overfull \\vbox") != std::string::npos ||
        log.find("(1 page") == std::string::npos)
    {
        throw std::runtime_error(
            "The letter does not fit on one page. Shorten it.");
    }

    // Only a finished new letter replaces the old one.
    fs::create_directories("Final");
    fs::copy_file(tempFolder + "Motivationsschreiben.pdf", finalPdf,
                  fs::copy_options::overwrite_existing);
}

std::string saveLetter(const json& letter)
{
    size_t length = 0;
    for (const std::string paragraph : letter.at("paragraphs"))
    {
        length += paragraph.size();
    }
    if (length > maxLetterBytes)
    {
        throw std::runtime_error(
            "The letter is too long for one page: " + std::to_string(length) +
            " of at most " + std::to_string(maxLetterBytes) +
            " bytes. Shorten it.");
    }

    // Nothing is deleted or written before the user has agreed.
    const std::string tex = fillDraft(letter);
    showLetter(letter);
    const std::string answer = askUser();

    if (answer == "n" || answer == "N" || answer == "nein")
    {
        return "Not saved: the user cancelled. Do not call save_letter again. "
               "Finish now.";
    }
    if (answer != "j" && answer != "J" && answer != "ja")
    {
        return "Not saved. The user wants this change: " + answer +
               "\nRevise the letter and call save_letter again. If the change "
               "claims something new about the applicant, the user vouches "
               "for it.";
    }

    buildPdf(tex);
    return "Saved as " + finalPdf + ".";
}

json textField(const std::string& description)
{
    return {{"type", "string"}, {"description", description}};
}

json listField(const std::string& description)
{
    return {{"type", "array"},
            {"items", {{"type", "string"}}},
            {"description", description}};
}
}

Tool makeSaveLetterTool()
{
    return {
        "save_letter",
        "Shows the finished letter to the user and saves it as a PDF if they "
        "agree. The result says whether it was saved or what to change. The "
        "layout, date, closing and signature are added automatically. Write "
        "plain text without LaTeX or Markdown.",
        {
            {"type", "object"},
            {"properties", {
                {"subject", textField(
                    "'Bewerbung als ' and the job title, without (m/w/d)")},
                {"salutation", textField(
                    "'Sehr geehrte Damen und Herren,' unless the job posting "
                    "names a contact person")},
                {"paragraphs", listField(
                    "3 or 4 paragraphs, together at most 1900 characters")},
                {"open_points", listField(
                    "In German: important requirements of the job that the CV "
                    "does not support. Only the user sees this list.")}
            }},
            {"required", {"subject", "salutation", "paragraphs", "open_points"}},
            {"additionalProperties", false}
        },
        saveLetter
    };
}
