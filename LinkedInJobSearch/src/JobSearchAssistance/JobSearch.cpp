#include "JobSearch.h"

#include <curl/curl.h>

#include <cmath>
#include <fstream>
#include <iostream>
#include <stdexcept>

namespace
{
size_t appendToString(char* data, size_t size, size_t count, void* output)
{
    std::string& text = *static_cast<std::string*>(output);
    if (text.size() > 10'000'000)
    {
        return 0;  // Far too much for a result page: curl stops here.
    }
    text.append(data, size * count);
    return size * count;
}

std::string urlEncode(const std::string& text)
{
    char* encoded = curl_easy_escape(nullptr, text.c_str(), 0);
    const std::string result = encoded != nullptr ? encoded : "";
    curl_free(encoded);
    return result;
}
}

std::string downloadJobs(
    const std::string& keywords, const std::string& location, int radiusKm)
{
    // LinkedIn expects the distance in miles.
    const std::string url =
        "https://www.linkedin.com/jobs-guest/jobs/api/seeMoreJobPostings/search"
        "?keywords=" + urlEncode(keywords) +
        "&location=" + urlEncode(location) +
        "&distance=" + std::to_string(std::lround(radiusKm * 0.621371)) +
        "&start=0";

    CURL* curl = curl_easy_init();
    if (curl == nullptr)
    {
        throw std::runtime_error("libcurl konnte nicht gestartet werden.");
    }

    std::string html;
    curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, appendToString);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &html);
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(curl, CURLOPT_PROTOCOLS_STR, "https");
    curl_easy_setopt(curl, CURLOPT_REDIR_PROTOCOLS_STR, "https");
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, 30L);  // Seconds
    curl_easy_setopt(
        curl, CURLOPT_USERAGENT,
        "Mozilla/5.0 (X11; Linux x86_64) AppleWebKit/537.36 "
        "(KHTML, like Gecko) Chrome/126.0.0.0 Safari/537.36");

    const CURLcode result = curl_easy_perform(curl);
    long httpCode = 0;
    curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &httpCode);
    curl_easy_cleanup(curl);

    if (result != CURLE_OK)
    {
        throw std::runtime_error(
            std::string("LinkedIn ist nicht erreichbar: ") +
            curl_easy_strerror(result));
    }
    if (httpCode == 429)
    {
        throw std::runtime_error(
            "LinkedIn hat die Anfrage begrenzt (HTTP 429, zu viele Anfragen). "
            "Versuche es später noch einmal.");
    }
    if (httpCode != 200 || html.empty())
    {
        throw std::runtime_error(
            "LinkedIn hat keine Jobs geliefert (HTTP " +
            std::to_string(httpCode) + ").");
    }

    std::ofstream("jobs_temp.html")
        << "<!DOCTYPE html>\n<html><head><meta charset=\"utf-8\"><title>Jobs: "
        << keywords << " - " << location << "</title></head>\n<body>\n"
        << html << "\n</body></html>\n";
    return html;
}
