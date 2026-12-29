#include "JobParser.h"

#include <libxml/HTMLparser.h>
#include <libxml/xpath.h>

namespace
{
// Returns the text that an XPath expression finds inside a node.
std::string findText(
    xmlXPathContextPtr context, xmlNodePtr node, const std::string& expression)
{
    // normalize-space removes line breaks and extra spaces.
    const std::string query = "normalize-space(" + expression + ")";
    xmlXPathSetContextNode(node, context);
    xmlXPathObjectPtr result =
        xmlXPathEvalExpression(BAD_CAST query.c_str(), context);
    if (result == nullptr)
    {
        return {};
    }

    const std::string text = reinterpret_cast<const char*>(result->stringval);
    xmlXPathFreeObject(result);
    return text;
}
}

std::vector<Job> parseJobsFromHtml(const std::string& html)
{
    std::vector<Job> jobs;
    htmlDocPtr document = htmlReadMemory(
        html.data(), static_cast<int>(html.size()), nullptr, "UTF-8",
        HTML_PARSE_RECOVER | HTML_PARSE_NOERROR | HTML_PARSE_NOWARNING |
            HTML_PARSE_NONET);
    if (document == nullptr)
    {
        return jobs;
    }

    // The spaces make sure that only the whole class name matches.
    xmlXPathContextPtr context = xmlXPathNewContext(document);
    xmlXPathObjectPtr cards = xmlXPathEvalExpression(
        BAD_CAST "//*[contains(concat(' ', normalize-space(@class), ' '), "
                 "' job-search-card ')]",
        context);

    const int count = xmlXPathNodeSetGetLength(cards->nodesetval);
    for (int index = 0; index < count; ++index)
    {
        xmlNodePtr card = cards->nodesetval->nodeTab[index];

        Job job;
        job.title = findText(
            context, card, ".//*[contains(@class, 'base-search-card__title')]");
        job.company = findText(
            context, card,
            ".//*[contains(@class, 'base-search-card__subtitle')]");
        job.location = findText(
            context, card,
            ".//*[contains(@class, 'job-search-card__location')]");
        job.url = findText(
            context, card,
            ".//*[contains(@class, 'base-card__full-link')]/@href");
        jobs.push_back(job);
    }

    xmlXPathFreeObject(cards);
    xmlXPathFreeContext(context);
    xmlFreeDoc(document);
    return jobs;
}
