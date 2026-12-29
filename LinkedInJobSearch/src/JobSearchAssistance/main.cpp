#include "JobMatches.h"
#include "JobParser.h"
#include "JobSearch.h"
#include "TextFile.h"

#include <nlohmann/json.hpp>

#include <cstdlib>
#include <exception>
#include <iostream>
#include <string>

namespace
{
// Enter keeps the default from config.json.
std::string ask(const std::string& question, const std::string& defaultValue)
{
    std::cout << question << " [" << defaultValue << "]: ";
    std::string input;
    std::getline(std::cin, input);
    return input.empty() ? defaultValue : input;
}
}

int main()
{
    try
    {
        const auto config = nlohmann::json::parse(
            readTextFile("config/config.json")).at("job_search");

        const std::string location = ask("Suchort", config.at("location"));
        const std::string defaultRadius =
            std::to_string(config.at("radius_km").get<int>());

        int radiusKm = 0;
        while (radiusKm <= 0)
        {
            radiusKm = std::atoi(
                ask("Suchradius in km (größer als 0)", defaultRadius).c_str());
        }

        std::cout << "\nStarte Jobsuche ...\n";
        saveJobMatches(parseJobsFromHtml(
            downloadJobs("C++ Developer", location, radiusKm)));
    }
    catch (const std::exception& error)
    {
        std::cerr << "Fehler: " << error.what() << '\n';
        return 1;
    }
}
