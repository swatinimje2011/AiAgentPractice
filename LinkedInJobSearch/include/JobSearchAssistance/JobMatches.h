#pragma once

#include <vector>

#include "Job.h"

// Scores the jobs by their titles, writes job_matches.md and creates an empty
// Stellenausschreibung file for every new job.
void saveJobMatches(std::vector<Job> jobs);
