// Host test for on-device web search parsers (Tavily, Serper, Brave, Wikipedia, provider auto-detect):
//   g++ -std=c++17 -Wall -Wextra -Werror -I firmware/src/assistant firmware/tests/test_web_search.cc
#include <cstdio>
#include <string>

#include "web_search.h"

using namespace assistant::web_search;

static int failures = 0;
#define CHECK(cond)                                         \
    do {                                                    \
        if (!(cond)) {                                      \
            printf("FAIL line %d: %s\n", __LINE__, #cond);  \
            ++failures;                                     \
        }                                                   \
    } while (0)

int main() {
    {  // Provider resolution & auto-detection.
        CHECK(ResolveProvider("auto", "") == "free");
        CHECK(ResolveProvider("free", "tvly-abc") == "free");
        CHECK(ResolveProvider("auto", "tvly-dev-123456") == "tavily");
        CHECK(ResolveProvider("auto", "BSAb1234567890") == "brave");
        CHECK(ResolveProvider("auto", "9f3c2a1b4e5d6f7a8b9c") == "serper");
        CHECK(ResolveProvider("tavily", "custom-key") == "tavily");
        CHECK(ResolveProvider("serper", "tvly-override") == "serper");
        CHECK(ResolveProvider("brave", "any-key") == "brave");
    }

    {  // JSON escaping & Unicode unescaping (Romanian diacritics).
        CHECK(EscapeJson("A \"test\"\nline\\") == "A \\\"test\\\"\\nline\\\\");
        const std::string escaped = R"({"t":"Bra\u0219ov \u0219i Constan\u021ba"})";
        CHECK(FindObjectString(escaped, 0, "t") == "Brașov și Constanța");
    }

    {  // Tavily response.
        const std::string json =
            R"({"query":"Brașov","answer":"Bra\u0219ov este un ora\u0219 din Transilvania.",)"
            R"("results":[{"title":"Brașov - Wikipedia","url":"https://ro.wikipedia.org","content":"Municipiul <b>Brașov</b> are circa 237.000 locuitori."},)"
            R"({"title":"Turism Brașov","content":"Piața Sfatului și Biserica Neagră."}]})";
        std::string out = ParseTavilyJson(json);
        CHECK(out.find("Răspuns: Brașov este un oraș din Transilvania.") != std::string::npos);
        CHECK(out.find("1. Brașov - Wikipedia - Municipiul Brașov are circa 237.000 locuitori.") != std::string::npos);
        CHECK(out.find("2. Turism Brașov - Piața Sfatului și Biserica Neagră.") != std::string::npos);
    }

    {  // Serper.dev response (answerBox + knowledgeGraph + organic).
        const std::string json =
            R"({"answerBox":{"answer":"44.4268° N, 26.1025° E"},)"
            R"("knowledgeGraph":{"title":"București","description":"Capitala României."},)"
            R"("organic":[{"title":"Primăria București","snippet":"Site oficial PMB."}]})";
        std::string out = ParseSerperJson(json);
        CHECK(out.find("Răspuns direct: 44.4268° N, 26.1025° E") != std::string::npos);
        CHECK(out.find("București: Capitala României.") != std::string::npos);
        CHECK(out.find("1. Primăria București - Site oficial PMB.") != std::string::npos);
    }

    {  // Brave Search response.
        const std::string json =
            R"({"type":"search","web":{"results":[{"title":"ESP32-S3","description":"Dual-core <strong>Xtensa LX7</strong> MCU with Wi-Fi &amp; BLE."}]}})";
        std::string out = ParseBraveJson(json);
        CHECK(out.find("1. ESP32-S3 - Dual-core Xtensa LX7 MCU with Wi-Fi & BLE.") != std::string::npos);
    }

    {  // Wikipedia search response.
        const std::string json =
            R"({"batchcomplete":"","query":{"search":[{"title":"Nicu\u0219or Dan","snippet":"<span class=\"searchmatch\">Nicu\u0219or</span> Dan este pre\u0219edintele Rom\u00e2niei."}]}})";
        std::string out = ParseWikipediaSearchJson(json);
        CHECK(out.find("1. Nicușor Dan - Nicușor Dan este președintele României.") != std::string::npos);
    }

    printf(failures ? "%d FAILED\n" : "web search: all passed\n", failures);
    return failures ? 1 : 0;
}
