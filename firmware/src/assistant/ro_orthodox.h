#pragma once
// Romanian Orthodox calendar (Calendar Ortodox — BOR):
//   - Offline Meeus Julian algorithm for Orthodox Easter (Învierea Domnului) for any year
//   - All movable feasts (Florii, Vinerea Mare, Paște, Izvorul Tămăduirii, Înălțare, Rusalii...)
//   - All fixed red-cross feasts and major Romanian saints
//   - Official BOR fasting periods, Wednesday/Friday fasts, fish dispensations, and Harți weeks
//   - Live HTML parser for https://doxologia.ro/calendar-ortodox/YYYYMM (daily Sinaxar enrichment)
// Pure C++17 with no ESP-IDF dependencies so it is unit-tested on the host.
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "ro_parsers.h"

namespace assistant::ro_orthodox {

struct Date {
    int day = 0;
    int month = 0;
    int year = 0;
};

struct DayInfo {
    std::string feast;        // primary feast / saint name (empty on ordinary days offline)
    std::string short_label;  // compact resting-screen label (<= ~24 chars, uses † U+2020 for red cross)
    std::string fasting;      // fasting / Harți note (empty on ordinary non-fasting days)
    bool red_cross = false;   // sărbătoare cu cruce roșie
    bool harti = false;       // zi cu harți (dezlegare la toate)
};

struct DoxologiaDay {
    std::string main_feast;  // red-cross / highlighted feast if any
    std::string saints;      // semicolon-separated saints of the day
    std::string info;        // e.g. "Harți", "Ajunul Crăciunului", "Denie"
    bool red_cross = false;
    bool fish = false;       // <span class="ev-peste">
    bool ok = false;
};

inline bool IsLeapGregorian(int year) {
    return (year % 4 == 0 && year % 100 != 0) || (year % 400 == 0);
}

inline bool IsValidDate(int day, int month, int year) {
    if (year < 1600 || year > 2500 || month < 1 || month > 12 || day < 1)
        return false;
    static const int kDays[] = {0, 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    int max_day = (month == 2 && IsLeapGregorian(year)) ? 29 : kDays[month];
    return day <= max_day;
}

// Gregorian date -> Julian Day Number.
inline long JdFromDate(int day, int month, int year) {
    int a = (14 - month) / 12;
    long y = year + 4800 - a;
    int m = month + 12 * a - 3;
    return day + (153 * m + 2) / 5 + 365 * y + y / 4 - y / 100 + y / 400 - 32045;
}

// Julian calendar date -> Julian Day Number (used to convert Meeus Julian Easter to Gregorian).
inline long JdFromJulianDate(int day, int month, int year) {
    int a = (14 - month) / 12;
    long y = year + 4800 - a;
    int m = month + 12 * a - 3;
    return day + (153 * m + 2) / 5 + 365 * y + y / 4 - 32083;
}

// Julian Day Number -> Gregorian date.
inline Date DateFromJd(long jd) {
    long a = jd + 32044;
    long b = (4 * a + 3) / 146097;
    long c = a - (146097 * b) / 4;
    long d = (4 * c + 3) / 1461;
    long e = c - (1461 * d) / 4;
    long m = (5 * e + 2) / 153;
    int day = static_cast<int>(e - (153 * m + 2) / 5 + 1);
    int month = static_cast<int>(m + 3 - 12 * (m / 10));
    int year = static_cast<int>(100 * b + d - 4800 + (m / 10));
    return {day, month, year};
}

// 0 = Duminică, 1 = Luni, ..., 6 = Sâmbătă.
inline int Weekday(long jd) { return static_cast<int>((jd + 1) % 7); }

inline const char* WeekdayRo(int wday) {
    static const char* kNames[] = {"Duminică", "Luni",   "Marți", "Miercuri",
                                   "Joi",      "Vineri", "Sâmbătă"};
    return kNames[(wday % 7 + 7) % 7];
}

inline const char* MonthRo(int month) {
    static const char* kMonths[] = {"",         "ianuarie",  "februarie", "martie",    "aprilie",
                                    "mai",      "iunie",     "iulie",     "august",    "septembrie",
                                    "octombrie","noiembrie", "decembrie"};
    return (month >= 1 && month <= 12) ? kMonths[month] : "";
}

// Meeus Julian Easter algorithm -> Gregorian date of Orthodox Easter (Paștele Ortodox).
inline Date OrthodoxEaster(int year) {
    int a = year % 4;
    int b = year % 7;
    int c = year % 19;
    int d = (19 * c + 15) % 30;
    int e = (2 * a + 4 * b - d + 34) % 7;
    int j_month = (d + e + 114) / 31;        // 3 = March, 4 = April (Julian)
    int j_day = ((d + e + 114) % 31) + 1;    // Julian day
    return DateFromJd(JdFromJulianDate(j_day, j_month, year));
}

inline long OrthodoxEasterJd(int year) {
    auto e = OrthodoxEaster(year);
    return JdFromDate(e.day, e.month, e.year);
}

struct FixedEntry {
    int key;  // month * 100 + day
    bool red_cross;
    const char* feast;
    const char* short_label;
};

inline const FixedEntry* LookupFixed(int day, int month) {
    static const FixedEntry kTable[] = {
        // Ianuarie
        {101, true,  "Tăierea-împrejur cea după trup a Domnului; Sfântul Vasile cel Mare", "Sf. Vasile cel Mare"},
        {106, true,  "Botezul Domnului (Boboteaza)", "Boboteaza"},
        {107, true,  "Soborul Sfântului Proroc Ioan Botezătorul (Sfântul Ion)", "Sf. Ioan Botezătorul"},
        {117, false, "Sfântul Cuvios Antonie cel Mare", "Sf. Antonie cel Mare"},
        {118, false, "Sfinții Ierarhi Atanasie și Chiril", "Sf. Atanasie și Chiril"},
        {120, false, "Sfântul Cuvios Eftimie cel Mare", "Sf. Eftimie cel Mare"},
        {125, false, "Sfântul Ierarh Grigorie Teologul", "Sf. Grigorie Teologul"},
        {130, true,  "Sfinții Trei Ierarhi: Vasile cel Mare, Grigorie Teologul și Ioan Gură de Aur", "Sf. Trei Ierarhi"},
        // Februarie
        {202, true,  "Întâmpinarea Domnului", "Întâmpinarea Domnului"},
        {210, false, "Sfântul Sfințit Mucenic Haralambie", "Sf. Haralambie"},
        // Martie
        {309, false, "Sfinții 40 de Mucenici din Sevastia", "Sf. 40 de Mucenici"},
        {325, true,  "Buna Vestire", "Buna Vestire"},
        // Aprilie
        {411, false, "Sfântul Ierarh Calinic de la Cernica", "Sf. Calinic de la Cernica"},
        {423, true,  "Sfântul Mare Mucenic Gheorghe, Purtătorul de biruință", "Sf. Gheorghe"},
        // Mai
        {521, true,  "Sfinții Mari Împărați și întocmai cu Apostolii Constantin și Elena", "Sf. Constantin și Elena"},
        // Iunie
        {602, false, "Sfântul Mare Mucenic Ioan cel Nou de la Suceava", "Sf. Ioan de la Suceava"},
        {624, true,  "Nașterea Sfântului Ioan Botezătorul (Sânzienele)", "Nașterea Sf. Ioan"},
        {629, true,  "Sfinții Apostoli Petru și Pavel", "Sf. Petru și Pavel"},
        // Iulie
        {702, false, "Sfântul Voievod Ștefan cel Mare", "Sf. Ștefan cel Mare"},
        {720, true,  "Sfântul Slăvitul Proroc Ilie Tesviteanul", "Sf. Proroc Ilie"},
        {727, false, "Sfântul Mare Mucenic și Tămăduitor Pantelimon", "Sf. Pantelimon"},
        // August
        {806, true,  "Schimbarea la Față a Domnului", "Schimbarea la Față"},
        {807, false, "Sfânta Cuvioasă Teodora de la Sihla", "Sf. Teodora de la Sihla"},
        {815, true,  "Adormirea Maicii Domnului (Sfânta Maria Mare)", "Adormirea Maicii Domnului"},
        {816, false, "Sfinții Martiri Brâncoveni", "Sf. Martiri Brâncoveni"},
        {829, true,  "Tăierea Capului Sfântului Ioan Botezătorul", "Tăierea Capului Sf. Ioan"},
        {830, false, "Sfântul Ierarh Alexandru", "Sf. Ierarh Alexandru"},
        // Septembrie
        {901, false, "Începutul Anului Bisericesc; Sfântul Cuvios Simeon Stâlpnicul", "Anul Nou Bisericesc"},
        {908, true,  "Nașterea Maicii Domnului (Sfânta Maria Mică)", "Nașterea Maicii Domnului"},
        {909, false, "Sfinții și Drepții Părinți Ioachim și Ana", "Sf. Ioachim și Ana"},
        {914, true,  "Înălțarea Sfintei Cruci", "Înălțarea Sfintei Cruci"},
        // Octombrie
        {1001, false, "Acoperământul Maicii Domnului", "Acoperământul Maicii"},
        {1014, true,  "Sfânta Cuvioasă Parascheva de la Iași", "Sf. Parascheva"},
        {1018, false, "Sfântul Apostol și Evanghelist Luca", "Sf. Evanghelist Luca"},
        {1026, true,  "Sfântul Mare Mucenic Dimitrie, Izvorâtorul de Mir", "Sf. Dimitrie"},
        {1027, true,  "Sfântul Cuvios Dimitrie cel Nou, Ocrotitorul Bucureștilor", "Sf. Dimitrie cel Nou"},
        // Noiembrie
        {1108, true,  "Soborul Sfinților Arhangheli Mihail și Gavriil", "Sf. Mihail și Gavriil"},
        {1111, false, "Sfântul Mare Mucenic Mina", "Sf. Mucenic Mina"},
        {1113, false, "Sfântul Ierarh Ioan Gură de Aur", "Sf. Ioan Gură de Aur"},
        {1114, false, "Sfântul Apostol Filip (Lăsatul secului pentru Postul Crăciunului)", "Sf. Apostol Filip"},
        {1121, true,  "Intrarea în Biserică a Maicii Domnului", "Intrarea în Biserică"},
        {1125, false, "Sfânta Mare Muceniță Ecaterina", "Sf. Ecaterina"},
        {1130, true,  "Sfântul Apostol Andrei, Ocrotitorul României", "Sf. Apostol Andrei"},
        // Decembrie
        {1204, false, "Sfânta Mare Muceniță Varvara", "Sf. Varvara"},
        {1205, false, "Sfântul Cuvios Sava cel Sfințit", "Sf. Sava cel Sfințit"},
        {1206, true,  "Sfântul Ierarh Nicolae", "Sf. Ierarh Nicolae"},
        {1207, false, "Sfânta Muceniță Filofteia de la Curtea de Argeș", "Sf. Filofteia"},
        {1212, false, "Sfântul Ierarh Spiridon", "Sf. Ierarh Spiridon"},
        {1213, false, "Sfântul Ierarh Dosoftei, Mitropolitul Moldovei", "Sf. Ierarh Dosoftei"},
        {1217, false, "Sfântul Proroc Daniel și Sfinții Trei Tineri", "Sf. Proroc Daniel"},
        {1218, false, "Sfântul Cuvios Daniil Sihastrul", "Sf. Daniil Sihastrul"},
        {1220, false, "Sfântul Sfințit Mucenic Ignatie Teoforul", "Sf. Ignatie Teoforul"},
        {1224, false, "Ajunul Crăciunului; Sfânta Muceniță Eugenia", "Ajunul Crăciunului"},
        {1225, true,  "Nașterea Domnului (Crăciunul)", "Crăciunul"},
        {1226, true,  "Soborul Maicii Domnului (A doua zi de Crăciun)", "Soborul Maicii Domnului"},
        {1227, true,  "Sfântul Apostol, Întâiul Mucenic și Arhidiacon Ștefan", "Sf. Ștefan"},
    };
    int key = month * 100 + day;
    for (const auto& e : kTable) {
        if (e.key == key)
            return &e;
    }
    return nullptr;
}

inline DayInfo LookupDay(int day, int month, int year) {
    DayInfo info;
    if (!IsValidDate(day, month, year))
        return info;
    long jd = JdFromDate(day, month, year);
    long easter = OrthodoxEasterJd(year);
    long diff = jd - easter;
    int wday = Weekday(jd);

    // 1. Movable feasts take priority on great feasts of the Easter cycle.
    struct Movable {
        long offset;
        bool red_cross;
        const char* feast;
        const char* short_label;
    };
    static const Movable kMovable[] = {
        {-70, false, "Duminica Vameșului și a Fariseului", "Vameșul și Fariseul"},
        {-63, false, "Duminica Întoarcerii Fiului Risipitor", "Fiul Risipitor"},
        {-57, false, "Sâmbăta Morților (Moșii de iarnă)", "Moșii de iarnă"},
        {-56, false, "Lăsatul secului de carne (Înfricoșătoarea Judecată)", "Lăsatul secului"},
        {-49, false, "Lăsatul secului de brânză (Izgonirea lui Adam din Rai)", "Lăsatul secului"},
        {-48, false, "Începutul Postului Mare (Postul Paștelui)", "Postul Paștelui"},
        {-8,  false, "Sâmbăta lui Lazăr", "Sâmbăta lui Lazăr"},
        {-7,  true,  "Intrarea Domnului în Ierusalim (Floriile)", "Floriile"},
        {-3,  false, "Joia Mare (Denia celor 12 Evanghelii)", "Joia Mare"},
        {-2,  true,  "Vinerea Mare (Vinerea Patimilor)", "Vinerea Mare"},
        {-1,  false, "Sâmbăta Mare", "Sâmbăta Mare"},
        {0,   true,  "Învierea Domnului (Sfintele Paști)", "Paștele"},
        {1,   true,  "A doua zi de Paște (Săptămâna Luminată)", "A doua zi de Paște"},
        {2,   true,  "A treia zi de Paște (Săptămâna Luminată)", "A treia zi de Paște"},
        {5,   true,  "Izvorul Tămăduirii", "Izvorul Tămăduirii"},
        {7,   false, "Duminica Tomii", "Duminica Tomii"},
        {39,  true,  "Înălțarea Domnului (Ispasul)", "Înălțarea Domnului"},
        {48,  false, "Sâmbăta Morților (Moșii de vară)", "Moșii de vară"},
        {49,  true,  "Pogorârea Sfântului Duh (Rusaliile)", "Rusaliile"},
        {50,  true,  "Sfânta Treime (Lunea Rusaliilor)", "Sfânta Treime"},
        {56,  false, "Duminica Tuturor Sfinților", "Tuturor Sfinților"},
    };
    const Movable* mov = nullptr;
    for (const auto& m : kMovable) {
        if (m.offset == diff) {
            mov = &m;
            break;
        }
    }
    const FixedEntry* fix = LookupFixed(day, month);

    if (mov != nullptr && fix != nullptr) {
        if (mov->red_cross || !fix->red_cross) {
            info.feast = std::string(mov->feast) + "; " + fix->feast;
            info.short_label = mov->short_label;
            info.red_cross = mov->red_cross || fix->red_cross;
        } else {
            info.feast = std::string(fix->feast) + "; " + mov->feast;
            info.short_label = fix->short_label;
            info.red_cross = true;
        }
    } else if (mov != nullptr) {
        info.feast = mov->feast;
        info.short_label = mov->short_label;
        info.red_cross = mov->red_cross;
    } else if (fix != nullptr) {
        info.feast = fix->feast;
        info.short_label = fix->short_label;
        info.red_cross = fix->red_cross;
    }

    if (info.red_cross && !info.short_label.empty())
        info.short_label = "\xE2\x80\xA0 " + info.short_label;  // † (U+2020)

    // 2. BOR fasting & Harți rules.
    const bool harti_craciun = (month == 12 && day >= 25) || (month == 1 && day <= 4);
    const bool harti_vames = (diff >= -69 && diff <= -63);
    const bool harti_luminata = (diff >= 1 && diff <= 6);
    const bool harti_rusalii = (diff >= 50 && diff <= 55);
    info.harti = harti_craciun || harti_vames || harti_luminata || harti_rusalii;

    long petru_pavel_start = easter + 57;
    long petru_pavel_end = JdFromDate(28, 6, year);
    const bool in_petru_pavel = (petru_pavel_start <= petru_pavel_end) &&
                                (jd >= petru_pavel_start && jd <= petru_pavel_end);
    const bool in_post_mare = (diff >= -48 && diff <= -1);
    const bool in_post_marii = (month == 8 && day >= 1 && day <= 14);
    const bool in_post_craciun = (month == 11 && day >= 15) || (month == 12 && day <= 24);

    if (info.harti) {
        info.fasting = "Harți (dezlegare la toate)";
    } else if (diff >= -55 && diff <= -49) {
        info.fasting = "Săptămâna Brânzei (dezlegare la ouă, lapte și brânză)";
    } else if (in_post_mare) {
        if (diff == -2)
            info.fasting = "Post negru (Vinerea Patimilor)";
        else if (diff == -7 || (month == 3 && day == 25))
            info.fasting = "Postul Paștelui (dezlegare la pește)";
        else
            info.fasting = "Postul Paștelui";
    } else if (in_petru_pavel) {
        if ((month == 6 && day == 24) || wday == 0 || wday == 6)
            info.fasting = "Postul Sf. Petru și Pavel (dezlegare la pește)";
        else
            info.fasting = "Postul Sf. Petru și Pavel";
    } else if (in_post_marii) {
        if (month == 8 && day == 6)
            info.fasting = "Postul Adormirii Maicii Domnului (dezlegare la pește)";
        else
            info.fasting = "Postul Adormirii Maicii Domnului";
    } else if (in_post_craciun) {
        bool craciun_fish =
            (month == 11 && (day == 21 || day == 30)) ||
            (month == 12 && (day == 6 || day == 12 || day == 13)) ||
            ((wday == 0 || wday == 6) &&
             ((month == 11 && day >= 21) || (month == 12 && day <= 20)));
        if (month == 12 && day == 24)
            info.fasting = "Ajunul Crăciunului (zi de post)";
        else if (craciun_fish)
            info.fasting = "Postul Crăciunului (dezlegare la pește)";
        else
            info.fasting = "Postul Crăciunului";
    } else if (month == 1 && day == 5) {
        info.fasting = "Ajunul Bobotezei (zi de post)";
    } else if (month == 8 && day == 29) {
        info.fasting = "Zi de post (Tăierea Capului Sf. Ioan Botezătorul)";
    } else if (month == 9 && day == 14) {
        info.fasting = "Zi de post (Înălțarea Sfintei Cruci)";
    } else if (wday == 3 || wday == 5) {
        info.fasting = info.red_cross ? "Zi de post (dezlegare la pește)" : "Zi de post";
    }

    return info;
}

// Compact second line for the resting screen (replaces the Vietnamese lunar date line).
inline std::string IdleStatus(int day, int month, int year) {
    auto info = LookupDay(day, month, year);
    if (!info.short_label.empty())
        return info.short_label;
    if (!info.fasting.empty()) {
        // Shorten long fasting descriptions to fit neatly on a 172 px portrait display.
        if (info.fasting.rfind("Postul Adormirii", 0) == 0)
            return "Postul Sf. Marii";
        if (info.fasting.rfind("Postul Sf. Petru", 0) == 0)
            return "Postul Sf. Petru și Pavel";
        if (info.fasting.rfind("Postul Paștelui", 0) == 0)
            return "Postul Paștelui";
        if (info.fasting.rfind("Postul Crăciunului", 0) == 0)
            return "Postul Crăciunului";
        if (info.fasting.rfind("Săptămâna Brânzei", 0) == 0)
            return "Săptămâna Brânzei";
        if (info.fasting.rfind("Harți", 0) == 0)
            return "Harți";
        return "Zi de post";
    }
    return "";
}

// Parse one day's entry from https://doxologia.ro/calendar-ortodox/YYYYMM.
inline DoxologiaDay ParseDoxologiaDay(const std::string& html, int day) {
    DoxologiaDay res;
    if (day < 1 || day > 31)
        return res;
    std::string needle = "<div class=\"initday\">" + std::to_string(day) + " ";
    size_t pos = html.find(needle);
    if (pos == std::string::npos)
        return res;
    size_t zi = html.find("<div class=\"calendar-zi", pos);
    if (zi == std::string::npos || zi - pos > 300)
        return res;
    size_t zi_end = html.find("</div>", zi);
    if (zi_end == std::string::npos)
        return res;
    std::string block = html.substr(zi, zi_end - zi);

    if (block.find("ev-peste") != std::string::npos)
        res.fish = true;

    // Collect <span class="ev-info">...</span> excluding liturgical tone notes ("glas X, voscr. Y").
    for (size_t p = 0; (p = block.find("class=\"ev-info\"", p)) != std::string::npos;) {
        size_t gt = block.find('>', p);
        size_t close = gt == std::string::npos ? std::string::npos : block.find("</span>", gt + 1);
        if (close == std::string::npos)
            break;
        std::string txt = ro::CleanText(block.substr(gt + 1, close - gt - 1));
        if (!txt.empty() && txt.find("glas ") == std::string::npos &&
            txt.find("voscr.") == std::string::npos) {
            if (txt.size() >= 2 && txt.front() == '(' && txt.back() == ')')
                txt = txt.substr(1, txt.size() - 2);
            if (!res.info.empty())
                res.info += "; ";
            res.info += txt;
        }
        p = close + 7;
    }

    auto strip_cross = [](std::string s) {
        const char* prefixes[] = {"(\xE2\x9C\x9D)", "\xE2\x9C\x9D)", "\xE2\x9C\x9D",
                                  "(\xE2\x80\xA0)", "\xE2\x80\xA0)", "\xE2\x80\xA0"};
        for (const char* pre : prefixes) {
            size_t len = std::strlen(pre);
            if (s.rfind(pre, 0) == 0)
                s.erase(0, len);
        }
        return ro::CleanText(std::move(s));
    };

    std::vector<std::string> red_items, other_items;
    for (size_t p = 0; (p = block.find("<a ", p)) != std::string::npos;) {
        size_t gt = block.find('>', p);
        size_t close = gt == std::string::npos ? std::string::npos : block.find("</a>", gt + 1);
        if (close == std::string::npos)
            break;
        std::string tag = block.substr(p, gt - p);
        if (tag.find("ev-zi") == std::string::npos) {
            std::string name = strip_cross(block.substr(gt + 1, close - gt - 1));
            if (!name.empty()) {
                bool is_red = tag.find("class=\"rosu\"") != std::string::npos ||
                              tag.find("class=\"rosub\"") != std::string::npos;
                if (is_red) {
                    res.red_cross = true;
                    red_items.push_back(std::move(name));
                } else {
                    other_items.push_back(std::move(name));
                }
            }
        }
        p = close + 4;
    }

    if (!red_items.empty()) {
        for (size_t i = 0; i < red_items.size(); ++i) {
            if (i > 0)
                res.main_feast += "; ";
            res.main_feast += red_items[i];
        }
    }
    int count = 0;
    for (const auto& s : other_items) {
        if (count >= 4)
            break;
        if (!res.saints.empty())
            res.saints += "; ";
        res.saints += s;
        ++count;
    }

    res.ok = !res.main_feast.empty() || !res.saints.empty();
    return res;
}

inline std::string FormatDateRo(const Date& d) {
    char buf[64];
    long jd = JdFromDate(d.day, d.month, d.year);
    std::snprintf(buf, sizeof(buf), "%s, %d %s %d", WeekdayRo(Weekday(jd)), d.day, MonthRo(d.month),
                  d.year);
    return std::string(buf);
}

// Offline summary of major Orthodox feasts and fasting periods for a given year.
inline std::string FormatYearFeasts(int year, const std::string& raw_feast) {
    std::string f = raw_feast;
    for (char& c : f)
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));

    long easter = OrthodoxEasterJd(year);
    auto fmt = [](long jd) { return FormatDateRo(DateFromJd(jd)); };
    auto fmt_fixed = [year](int d, int m) { return FormatDateRo(Date{d, m, year}); };

    if (f.find("florii") != std::string::npos || f.find("ierusalim") != std::string::npos)
        return "Floriile (Intrarea Domnului în Ierusalim) în " + std::to_string(year) + ": " +
               fmt(easter - 7) + ".";
    if (f.find("vinere") != std::string::npos || f.find("patim") != std::string::npos)
        return "Vinerea Mare în " + std::to_string(year) + ": " + fmt(easter - 2) + ".";
    if (f.find("izvor") != std::string::npos)
        return "Izvorul Tămăduirii în " + std::to_string(year) + ": " + fmt(easter + 5) + ".";
    if (f.find("inaltar") != std::string::npos || f.find("înălț") != std::string::npos ||
        f.find("ispas") != std::string::npos)
        return "Înălțarea Domnului (Ispasul) în " + std::to_string(year) + ": " + fmt(easter + 39) +
               ".";
    if (f.find("rusalii") != std::string::npos || f.find("treime") != std::string::npos)
        return "Rusaliile în " + std::to_string(year) + ": " + fmt(easter + 49) +
               ", iar Sfânta Treime: " + fmt(easter + 50) + ".";
    if (f.find("postul_past") != std::string::npos || f.find("postul mare") != std::string::npos ||
        (f.find("post") != std::string::npos && f.find("past") != std::string::npos))
        return "Postul Paștelui în " + std::to_string(year) + ": din " + fmt(easter - 48) +
               " până în " + fmt(easter - 1) + " (Lăsatul secului de brânză: " + fmt(easter - 49) +
               ").";
    if (f.find("petru") != std::string::npos || f.find("pavel") != std::string::npos) {
        long start = easter + 57, end = JdFromDate(28, 6, year);
        std::string post =
            start <= end ? ("Postul Sf. Petru și Pavel: " + fmt(start) + " – " + fmt(end) + ". ")
                         : "În acest an Postul Sf. Petru și Pavel nu are zile (Rusaliile sunt târzii). ";
        return post + "Sărbătoarea Sfinților Apostoli Petru și Pavel: " + fmt_fixed(29, 6) + ".";
    }
    if (f.find("craciun") != std::string::npos || f.find("crăciun") != std::string::npos)
        return "Postul Crăciunului: 15 noiembrie – 24 decembrie " + std::to_string(year) +
               ". Crăciunul: " + fmt_fixed(25, 12) + ".";
    if (f.find("maria") != std::string::npos || f.find("adormir") != std::string::npos)
        return "Postul Adormirii Maicii Domnului: 1 – 14 august " + std::to_string(year) +
               ". Adormirea Maicii Domnului: " + fmt_fixed(15, 8) + ".";
    if (f.find("paste") != std::string::npos || f.find("paște") != std::string::npos ||
        f.find("inviere") != std::string::npos || f.find("înviere") != std::string::npos)
        return "Paștele Ortodox în " + std::to_string(year) + " cade " + fmt(easter) +
               " (Floriile: " + fmt(easter - 7) + ", Înălțarea: " + fmt(easter + 39) +
               ", Rusaliile: " + fmt(easter + 49) + ").";
    if (f.find("bobote") != std::string::npos)
        return "Boboteaza în " + std::to_string(year) + ": " + fmt_fixed(6, 1) + ".";
    if (f.find("andrei") != std::string::npos)
        return "Sfântul Apostol Andrei în " + std::to_string(year) + ": " + fmt_fixed(30, 11) + ".";
    if (f.find("nicolae") != std::string::npos)
        return "Sfântul Ierarh Nicolae în " + std::to_string(year) + ": " + fmt_fixed(6, 12) + ".";
    if (f.find("gheorghe") != std::string::npos)
        return "Sfântul Mare Mucenic Gheorghe în " + std::to_string(year) + ": " + fmt_fixed(23, 4) +
               ".";

    long pp_start = easter + 57, pp_end = JdFromDate(28, 6, year);
    std::string out = "Calendar ortodox " + std::to_string(year) + " — sărbători cu dată schimbătoare și posturi:\n";
    out += "- Postul Paștelui: " + fmt(easter - 48) + " – " + fmt(easter - 1) + "\n";
    out += "- Floriile: " + fmt(easter - 7) + "\n";
    out += "- Vinerea Mare: " + fmt(easter - 2) + "\n";
    out += "- Paștele Ortodox: " + fmt(easter) + "\n";
    out += "- Înălțarea Domnului: " + fmt(easter + 39) + "\n";
    out += "- Rusaliile: " + fmt(easter + 49) + "\n";
    if (pp_start <= pp_end)
        out += "- Postul Sf. Petru și Pavel: " + fmt(pp_start) + " – " + fmt(pp_end) + "\n";
    out += "- Postul Sf. Marii: 1 – 14 august\n";
    out += "- Postul Crăciunului: 15 noiembrie – 24 decembrie\n";
    return out;
}

}  // namespace assistant::ro_orthodox
