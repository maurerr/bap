// Host test for on-device web search parsers (Exa.ai, Tavily, Brave, Wikipedia, provider auto-detect):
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
    {  // Provider resolution & auto-detection (Exa.ai default).
        CHECK(ResolveProvider("exa", "") == "free");
        CHECK(ResolveProvider("auto", "") == "free");
        CHECK(ResolveProvider("free", "tvly-abc") == "free");
        CHECK(ResolveProvider("exa", "12345678-aaaa-bbbb-cccc-1234567890ab") == "exa");
        CHECK(ResolveProvider("auto", "12345678-aaaa-bbbb-cccc-1234567890ab") == "exa");
        CHECK(ResolveProvider("auto", "tvly-dev-123456") == "tavily");
        CHECK(ResolveProvider("auto", "BSAb1234567890") == "brave");
        CHECK(ResolveProvider("tavily", "custom-key") == "tavily");
        CHECK(ResolveProvider("brave", "any-key") == "brave");
    }

    {  // JSON escaping & Unicode unescaping (Romanian diacritics).
        CHECK(EscapeJson("A \"test\"\nline\\") == "A \\\"test\\\"\\nline\\\\");
        const std::string escaped = R"({"t":"Bra\u0219ov \u0219i Constan\u021ba"})";
        CHECK(FindObjectString(escaped, 0, "t") == "Brașov și Constanța");
    }

    {  // Exa.ai response (highlights array + text fallback).
        const std::string json =
            R"({"requestId":"abc","results":[)"
            R"({"title":"Bra\u0219ov - Wikipedia","url":"https://ro.wikipedia.org/wiki/Bra%C8%99ov",)"
            R"("highlights":["Bra\u0219ov este un municipiu din Transilvania.","Are aproximativ 237.000 de locuitori."]},)"
            R"({"title":"Ghid Turistic","text":"Piața Sfatului &amp; Biserica Neagră."}]})";
        std::string out = ParseExaJson(json);
        CHECK(out.find("1. Brașov - Wikipedia - Brașov este un municipiu din Transilvania. Are aproximativ 237.000 de locuitori.") != std::string::npos);
        CHECK(out.find("2. Ghid Turistic - Piața Sfatului & Biserica Neagră.") != std::string::npos);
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
