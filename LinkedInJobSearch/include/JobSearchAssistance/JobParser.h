#pragma once

#include <string>
#include <vector>

#include "Job.h"

std::vector<Job> parseJobsFromHtml(const std::string& html);
