#pragma once

#include "Agent.h"

constexpr const char* letterDraftFile =
    "MotivationSchreiben/SwatiChristl_MotivationSchreiben.tex";

// Shows a finished letter to the user and, after their approval, builds
// Final/Motivationsschreiben.pdf from it.
Tool makeSaveLetterTool();
