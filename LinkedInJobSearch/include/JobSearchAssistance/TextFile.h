#pragma once

#include <fstream>
#include <iterator>
#include <stdexcept>
#include <string>

inline std::string readTextFile(const std::string& filename)
{
    std::ifstream file(filename);
    if (!file)
    {
        throw std::runtime_error(
            "Die Datei konnte nicht geöffnet werden: " + filename);
    }
    return {std::istreambuf_iterator<char>(file), {}};
}
