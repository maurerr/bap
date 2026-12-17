// Host test for Romanian Orthodox calendar (Meeus Easter, movable/fixed feasts, BOR fasting, Doxologia parser):
//   g++ -std=c++17 -Wall -Wextra -Werror -I firmware/src/assistant firmware/tests/test_ro_orthodox.cc
#include <cstdio>
#include <string>

#include "ro_orthodox.h"

using namespace assistant::ro_orthodox;

static int failures = 0;
#define CHECK(cond)                                         \
    do {                                                    \
        if (!(cond)) {                                      \
            printf("FAIL line %d: %s\n", __LINE__, #cond);  \
            ++failures;                                     \
        }                                                   \
    } while (0)

int main() {
    {  // Published Orthodox Easter dates (Gregorian) 2020..2030.
        struct Case {
            int year, month, day;
        } cases[] = {
            {2020, 4, 19}, {2021, 5, 2},  {2022, 4, 24}, {2023, 4, 16}, {2024, 5, 5},
            {2025, 4, 20}, {2026, 4, 12}, {2027, 5, 2},  {2028, 4, 16}, {2029, 4, 8},
            {2030, 4, 28},
        };
        for (const auto& c : cases) {
            auto e = OrthodoxEaster(c.year);
            CHECK(e.year == c.year && e.month == c.month && e.day == c.day);
            CHECK(Weekday(JdFromDate(e.day, e.month, e.year)) == 0);  // always Sunday
        }
    }

    {  // 2026 movable feasts & fasting checks (Easter = 12 April 2026).
        auto florii = LookupDay(5, 4, 2026);
        CHECK(florii.red_cross);
        CHECK(florii.feast.find("Floriile") != std::string::npos);
        CHECK(florii.fasting.find("dezlegare la pește") != std::string::npos);

        auto vinerea_mare = LookupDay(10, 4, 2026);
        CHECK(vinerea_mare.red_cross);
        CHECK(vinerea_mare.fasting.find("Post negru") != std::string::npos);

        auto paste = LookupDay(12, 4, 2026);
        CHECK(paste.red_cross);
        CHECK(paste.short_label == "\xE2\x80\xA0 Paștele");

        auto miercuri_luminata = LookupDay(15, 4, 2026);
        CHECK(miercuri_luminata.harti);
        CHECK(miercuri_luminata.fasting.find("Harți") != std::string::npos);

        auto inaltare = LookupDay(21, 5, 2026);  // 12 Apr + 39 = 21 May 2026
        CHECK(inaltare.red_cross);
        CHECK(inaltare.feast.find("Înălțarea Domnului") != std::string::npos);

        auto rusalii = LookupDay(31, 5, 2026);  // 12 Apr + 49 = 31 May 2026
        CHECK(rusalii.red_cross);
        CHECK(rusalii.feast.find("Rusaliile") != std::string::npos);

        // Postul Sf. Petru și Pavel 2026: Mon after All Saints (7 Jun) = 8 Jun..28 Jun.
        auto pp = LookupDay(10, 6, 2026);
        CHECK(pp.fasting.find("Postul Sf. Petru") != std::string::npos);
    }

    {  // Fixed feasts, fasting & idle status.
        auto craciun = LookupDay(25, 12, 2026);
        CHECK(craciun.red_cross && craciun.harti);
        CHECK(IdleStatus(25, 12, 2026) == "\xE2\x80\xA0 Crăciunul");

        auto dec17 = LookupDay(17, 12, 2026);
        CHECK(!dec17.red_cross);
        CHECK(dec17.feast.find("Daniel") != std::string::npos);
        CHECK(dec17.fasting.find("Postul Crăciunului") != std::string::npos);
        CHECK(IdleStatus(17, 12, 2026) == "Sf. Proroc Daniel");

        auto dec16 = LookupDay(16, 12, 2026);  // Wednesday in Postul Crăciunului
        CHECK(IdleStatus(16, 12, 2026) == "Postul Crăciunului");

        auto aug29 = LookupDay(29, 8, 2026);  // Saturday, but strict fast
        CHECK(aug29.red_cross);
        CHECK(aug29.fasting.find("Zi de post") != std::string::npos);

        auto nov21 = LookupDay(21, 11, 2026);  // Intrarea în Biserică: red cross + fish
        CHECK(nov21.red_cross);
        CHECK(nov21.fasting.find("dezlegare la pește") != std::string::npos);
    }

    {  // Doxologia HTML parser (red cross, saints, fish, ev-info, skipping ev-zi & glas).
        const std::string html =
            R"(<div class="initday">5 D</div></a></div><div class="large-11 cell">)"
            R"(<div class="calendar-zi rosu"><a href="/a" class=""> Sfânta Teodora</a>)"
            R"(<br><a href="/b" class="rosub">(✝) Intrarea Domnului în Ierusalim (Floriile)</a>)"
            R"(<a href="/ev" class="ev-zi">Ev. Ioan 12</a>)"
            R"(<span class="ev-info">glas 1, voscr. 1</span>)"
            R"(<span class="ev-info">(Denie)</span><span class="ev-peste"></span></div></div>)";
        auto d = ParseDoxologiaDay(html, 5);
        CHECK(d.ok && d.red_cross && d.fish);
        CHECK(d.main_feast == "Intrarea Domnului în Ierusalim (Floriile)");
        CHECK(d.saints == "Sfânta Teodora");
        CHECK(d.info == "Denie");
    }

    {  // Year feast helper.
        std::string out = FormatYearFeasts(2027, "paste");
        CHECK(out.find("2 mai 2027") != std::string::npos);
        std::string all = FormatYearFeasts(2026, "all");
        CHECK(all.find("12 aprilie 2026") != std::string::npos);
        CHECK(all.find("31 mai 2026") != std::string::npos);
    }

    printf(failures ? "%d FAILED\n" : "ro orthodox: all passed\n", failures);
    return failures ? 1 : 0;
}
