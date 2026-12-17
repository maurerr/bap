// Host test for Romanian data source parsers (BNR FX/Gold, Digi24 RSS, BVB, Loto49, holidays):
//   g++ -std=c++17 -Wall -Wextra -Werror -I firmware/src/assistant firmware/tests/test_ro_parsers.cc
#include <cstdio>
#include <string>

#include "ro_parsers.h"

using namespace assistant::ro;

static int failures = 0;
#define CHECK(cond)                                         \
    do {                                                    \
        if (!(cond)) {                                      \
            printf("FAIL line %d: %s\n", __LINE__, #cond);  \
            ++failures;                                     \
        }                                                   \
    } while (0)

int main() {
    {  // BNR XML: standard currency, multiplier=100 currency, gold XAU, missing code.
        const std::string xml =
            R"(<?xml version="1.0" encoding="utf-8"?><DataSet><Body><Cube date="2026-12-16">)"
            R"(<Rate currency="EUR">5.3459</Rate>)"
            R"(<Rate currency="HUF" multiplier="100">1.4522</Rate>)"
            R"(<Rate currency="USD">4.9913</Rate>)"
            R"(<Rate currency="XAU">585.7832</Rate>)"
            R"(</Cube></Body></DataSet>)";

        auto eur = ParseBnrRate(xml, "eur");
        CHECK(eur.ok && eur.currency == "EUR" && eur.multiplier == 1);
        CHECK(eur.value == "5.3459" && eur.date == "2026-12-16");
        CHECK(ParseBnrRate(xml, "euro").currency == "EUR");
        CHECK(ParseBnrRate(xml, "dolari").currency == "USD");
        CHECK(NormalizeCurrencyCode("forinți") == "HUF");

        auto huf = ParseBnrRate(xml, "HUF");
        CHECK(huf.ok && huf.multiplier == 100 && huf.value == "1.4522");

        auto miss = ParseBnrRate(xml, "XYZ");
        CHECK(!miss.ok);

        std::string gold = FormatBnrGold(xml);
        CHECK(gold.find("585.78 lei pe gram") != std::string::npos);
        CHECK(gold.find("109.58 euro/gram") != std::string::npos);
        CHECK(gold.find("2026-12-16") != std::string::npos);
    }

    {  // Digi24 RSS with CDATA, HTML tags, and entities.
        const std::string rss =
            R"(<rss><channel>)"
            R"(<item><title><![CDATA[Prima știre &amp; test &#8211; azi]]></title>)"
            R"(<description><![CDATA[<img src="a.jpg"/><p>Text &quot;curat&quot; din România.</p>]]></description></item>)"
            R"(<item><title>A doua știre</title><description></description></item>)"
            R"(</channel></rss>)";
        std::string out = ParseRssHeadlines(rss, 5);
        CHECK(out.find("1. Prima știre & test - azi - Text \"curat\" din România.\n") != std::string::npos);
        CHECK(out.find("2. A doua știre\n") != std::string::npos);
    }

    {  // BVB positive and negative index profiles.
        const std::string pos_html =
            R"(<tr><td><div class="value pBot10"><b>34.478,67</b></div>)"
            R"(<div class="date small">17.12.2026 12:51:57</div></div>)"
            R"(<span id='index-perChange' class='positive dropup'>1,09%<span></span>)";
        auto bet = ParseBvbIndex(pos_html, "BET");
        CHECK(bet.ok && bet.value == "34.478,67" && bet.change == "1,09%" &&
              bet.date == "17.12.2026 12:51:57");

        const std::string neg_html =
            R"(<div class="value pBot10"><b>114.276,98</b></div>)"
            R"(<div class="date small">17.12.2026 12:48:40</div>)"
            R"(<span id='index-perChange' class='red'>-0,05%<span>)";
        auto fi = ParseBvbIndex(neg_html, "BET-FI");
        CHECK(fi.ok && fi.value == "114.276,98" && fi.change == "-0,05%");

        const std::string home_html =
            R"(<script>IndexC('[{"I":"BET","V":34523.85,"P":1.22},{"I":"BET-TR","V":83455.91,"P":1.22},)"
            R"({"I":"BET-FI","V":114998.4,"P":-0.58},{"I":"BET-NG","V":2774.84,"P":1.65}]');</script>)";
        auto home = ParseBvbHomeIndices(home_html);
        CHECK(home.size() == 4);
        CHECK(home[0].name == "BET" && home[0].value == "34523.85" && home[0].change == "1.22%");
        CHECK(home[2].name == "BET-FI" && home[2].value == "114998.40" && home[2].change == "-0.58%");
    }

    {  // Loto49 6/49 and Joker HTML.
        const std::string loto_html =
            R"(<h1>Rezultate Tragerea Loto 6/49</h1>)"
            R"(<h2>Rezultate Tragerea Loto 6/49 &#8211; Duminică, 13 Decembrie 2026</h2>)"
            R"( <p><strong>35, 16, 9, 40, 30, 37</strong></p>)";
        auto r = ParseLoto49(loto_html);
        CHECK(r.ok);
        CHECK(r.heading == "Rezultate Tragerea Loto 6/49 - Duminică, 13 Decembrie 2026");
        CHECK(r.numbers == "35, 16, 9, 40, 30, 37");

        const std::string joker_html =
            R"(<h2>Rezultate Tragerea Joker &#8211; Duminică, 13 Decembrie 2026</h2>)"
            R"(<p><strong>28, 19, 30, 3, 5 + 9</strong></p>)";
        auto j = ParseLoto49(joker_html);
        CHECK(j.ok && j.numbers == "28, 19, 30, 3, 5 + 9");
    }

    {  // Fixed Romanian holidays.
        CHECK(std::string(FixedHoliday(1, 12)) == "Ziua Națională");
        CHECK(std::string(FixedHoliday(25, 12)) == "Crăciunul");
        CHECK(FixedHoliday(17, 12) == nullptr);
    }

    printf(failures ? "%d FAILED\n" : "ro parsers: all passed\n", failures);
    return failures ? 1 : 0;
}
