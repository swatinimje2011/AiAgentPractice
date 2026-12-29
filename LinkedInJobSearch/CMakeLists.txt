cmake_minimum_required(VERSION 3.20)
project(linkedin_job_search LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(CURL REQUIRED)
find_package(nlohmann_json REQUIRED)
find_package(LibXml2 REQUIRED)

# Group 1: find jobs and write job_matches.md
add_executable(ai_job_agent
    src/JobSearchAssistance/main.cpp
    src/JobSearchAssistance/JobSearch.cpp
    src/JobSearchAssistance/JobParser.cpp
    src/JobSearchAssistance/JobMatches.cpp)
target_include_directories(ai_job_agent PRIVATE include/JobSearchAssistance)
target_link_libraries(ai_job_agent PRIVATE
    CURL::libcurl LibXml2::LibXml2 nlohmann_json::nlohmann_json)

# Group 2: write the Motivationsschreiben. It also uses Job.h and TextFile.h
# from group 1.
add_executable(letter_agent
    src/ApplicationAssistance/letter_agent.cpp
    src/ApplicationAssistance/Agent.cpp
    src/ApplicationAssistance/Claude.cpp
    src/ApplicationAssistance/SaveLetter.cpp)
target_include_directories(letter_agent PRIVATE
    include/ApplicationAssistance include/JobSearchAssistance)
target_link_libraries(letter_agent PRIVATE nlohmann_json::nlohmann_json)
