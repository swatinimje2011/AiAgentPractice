#pragma once

#include <string>

struct Job
{
    std::string title;
    std::string company;
    std::string location;
    std::string url;
    std::string postingFile;  // The file with the Stellenausschreibung.
};
