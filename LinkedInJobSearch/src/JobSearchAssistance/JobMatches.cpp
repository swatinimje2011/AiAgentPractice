#include "JobMatches.h"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <regex>
#include <stdexcept>
#include <string>

namespace
{
// 1 point without a match, then 6, 8 or 10 for one, two or three skills.
int scoreTitle(std::string title)
{
    std::transform(title.begin(), title.end(), title.begin(),
                   [](unsigned char letter) { return std::tolower(letter); });

    int matches = 0;
    for (const char* skill : {"c++", "automotive", "robotics"})
    {
        matches += title.find(skill) != std::string::npos;
    }
    return matches == 0 ? 1 : 4 + 2 * matches;
}

// The texts come from the internet and must not change the table: '|' starts a
// new column, the others start links and HTML. Control characters could change
// what the terminal shows. Links may only lead to LinkedIn.
void cleanJob(Job& job)
{
    for (std::string* text : {&job.title, &job.company, &job.location})
    {
        *text = std::regex_replace(*text, std::regex("[|<>\\[\\]`]"), "/");
        *text = std::regex_replace(*text, std::regex("[\\x00-\\x1f\\x7f]"), " ");
    }
    if (!std::regex_match(job.url, std::regex(
            "https://([a-z]+\\.)?linkedin\\.com/[^\\s|()<>]*")))
    {
        job.url.clear();
    }
}

// The number in job_matches.md changes with every search, so the file is named
// after LinkedIn's job id: the last number in the link, before any '?'.
std::string makePostingFilename(const Job& job)
{
    std::string key = job.company + "-" + job.title;  // If there is no link.
    std::smatch id;
    if (std::regex_search(job.url, id, std::regex("([0-9]{6,})/?(\\?|$)")))
    {
        key = id[1];
    }
    key = std::regex_replace(key, std::regex("[^A-Za-z0-9]"), "_");
    return "jobs_temp_files/Stellenausschreibung_" + key.substr(0, 80) + ".md";
}

// An existing file is never changed, so a pasted text survives a new search.
void createPostingFile(const Job& job)
{
    if (std::filesystem::exists(job.postingFile))
    {
        return;
    }

    std::filesystem::create_directories("jobs_temp_files");
    std::ofstream(job.postingFile)
        << "# " << job.title << "\n\n- Firma: " << job.company
        << "\n- Ort: " << job.location << "\n- LinkedIn: "
        << (job.url.empty() ? "kein Link vorhanden"
                            : job.url.substr(0, job.url.find('?')))
        << "\n\n## Stellenausschreibung\n\n"
           "<!-- NOCH LEER: Text der Stelle unter dieser Zeile einfügen. -->\n";
}
}

void saveJobMatches(std::vector<Job> jobs)
{
    std::ofstream file("job_matches.md");
    if (!file)
    {
        throw std::runtime_error("job_matches.md konnte nicht geöffnet werden.");
    }
    file << "# Job Matches\n\n"
            "| Nr. | Score | Titel | Firma | Ort | Basis | Link | "
            "Stellenausschreibung |\n"
            "|---:|---:|---|---|---|---|---|---|\n";

    int number = 0;
    for (Job& job : jobs)
    {
        cleanJob(job);
        job.postingFile = makePostingFilename(job);
        createPostingFile(job);

        ++number;
        const int score = scoreTitle(job.title);
        std::cout << number << ". " << job.title << " | " << job.company
                  << " | " << job.location << " | " << score << "/10\n";
        file << "| " << number << " | " << score << " | " << job.title << " | "
             << job.company << " | " << job.location
             << " | Title only | [Stelle ansehen](" << job.url
             << ") | [Text ansehen](" << job.postingFile << ") |\n";
    }
    std::cout << number << " Jobs gespeichert in job_matches.md\n";
}
