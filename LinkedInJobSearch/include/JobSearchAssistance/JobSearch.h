#pragma once

#include <string>

// Downloads the first 10 LinkedIn jobs, saves them in jobs_temp.html and
// returns the HTML. Throws std::runtime_error if there is no result.
std::string downloadJobs(
    const std::string& keywords, const std::string& location, int radiusKm);
