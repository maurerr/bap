#pragma once
// Pure C++ parsers for Romanian data sources (BNR FX/Gold XML, Digi24 RSS, BVB indices,
// Loto49 results, and fixed Romanian holidays). No ESP-IDF headers so they are tested on host.
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace assistant::ro {

inline std::string Between(const std::string& s, const char* a, const char* b, size_t from = 0,
                           size_t* end = nullptr) {
    size_t i = s.find(a, from);
    if (i == std::string::npos)
        return {};
    i += std::strlen(a);
    size_t j = s.find(b, i);
    if (j == std::string::npos)
        return {};
    if (end)
        *end = j + std::strlen(b);
    return s.substr(i, j - i);
}

inline std::string CleanText(std::string t) {
    auto strip_lit = [&t](const char* a) {
        for (size_t p; (p = t.find(a)) != std::string::npos;)
            t.erase(p, std::strlen(a));
    };
    strip_lit("<![CDATA[");
    strip_lit("]]>");

    // Strip any embedded HTML tags (e.g. <img>, <p>, <br/> inside RSS descriptions).
    std::string no_tags;
    no_tags.reserve(t.size());
    bool in_tag = false;
    for (char c : t) {
        if (c == '<') {
            in_tag = true;
            no_tags.push_back(' ');
        } else if (c == '>') {
            in_tag = false;
        } else if (!in_tag) {
            no_tags.push_back(c);
        }
    }
    t = std::move(no_tags);

    const char* ent[][2] = {
        {"&amp;", "&"},    {"&quot;", "\""}, {"&#39;", "'"},    {"&apos;", "'"},
        {"&lt;", "<"},     {"&gt;", ">"},    {"&nbsp;", " "},   {"&#8211;", "-"},
        {"&#8212;", "-"},  {"&ndash;", "-"}, {"&mdash;", "-"},  {"&hellip;", "..."},
        {"&#8230;", "..."},{"&laquo;", "\""},{"&raquo;", "\""}, {"&bdquo;", "\""},
        {"&ldquo;", "\""}, {"&rdquo;", "\""},
    };
    for (auto& e : ent) {
        for (size_t p; (p = t.find(e[0])) != std::string::npos;)
            t.replace(p, std::strlen(e[0]), e[1]);
    }

    // Collapse runs of whitespace.
    std::string out;
    out.reserve(t.size());
    bool prev_space = true;
    for (unsigned char c : t) {
        if (c == ' ' || c == '\n' || c == '\r' || c == '\t') {
            if (!prev_space) {
                out.push_back(' ');
                prev_space = true;
            }
        } else {
            out.push_back(static_cast<char>(c));
            prev_space = false;
        }
    }
    if (!out.empty() && out.back() == ' ')
        out.pop_back();
    return out;
}

inline void TruncateUtf8(std::string& s, size_t max_bytes) {
    if (s.size() <= max_bytes)
        return;
    size_t n = max_bytes;
    while (n > 0 && (static_cast<unsigned char>(s[n]) & 0xC0) == 0x80)
        --n;
    s.resize(n);
}

struct BnrRate {
    std::string date;
    std::string currency;
    int multiplier = 1;
    std::string value;
    bool ok = false;
};

// Normalize Romanian/English spoken currency names to ISO 4217 codes used by BNR.
inline std::string NormalizeCurrencyCode(const std::string& raw) {
    std::string s = CleanText(raw);
    for (char& c : s)
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    if (s.empty() || s == "euro" || s == "eur")
        return "EUR";
    if (s.find("dolar") != std::string::npos || s == "dollar" || s == "dollars" || s == "usd")
        return "USD";
    if (s.find("lir") != std::string::npos || s == "pound" || s == "pounds" || s == "gbp")
        return "GBP";
    if (s.find("franc") != std::string::npos || s == "chf")
        return "CHF";
    if (s.find("forin") != std::string::npos || s == "huf")
        return "HUF";
    if (s.find("mold") != std::string::npos || s == "mdl")
        return "MDL";
    if (s.find("zlo") != std::string::npos || s == "pln")
        return "PLN";
    if (s.find("yen") != std::string::npos || s == "jpy")
        return "JPY";
    if (s.find("aur") != std::string::npos || s == "gold" || s == "xau")
        return "XAU";
    for (char& c : s)
        c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return s;
}

// Parse https://curs.bnr.ro/nbrfxrates.xml for one currency (e.g. "EUR", "USD", "HUF", "XAU").
inline BnrRate ParseBnrRate(const std::string& xml, const std::string& raw_code) {
    BnrRate r;
    std::string code = NormalizeCurrencyCode(raw_code);
    r.currency = code;
    r.date = Between(xml, "<Cube date=\"", "\"");

    std::string needle = "<Rate currency=\"" + code + "\"";
    size_t at = xml.find(needle);
    if (at == std::string::npos)
        return r;
    size_t gt = xml.find('>', at);
    if (gt == std::string::npos)
        return r;
    size_t close = xml.find("</Rate>", gt + 1);
    if (close == std::string::npos)
        return r;

    std::string attrs = xml.substr(at, gt - at);
    std::string mult = Between(attrs, "multiplier=\"", "\"");
    if (!mult.empty()) {
        int m = std::atoi(mult.c_str());
        if (m > 0)
            r.multiplier = m;
    }
    r.value = CleanText(xml.substr(gt + 1, close - gt - 1));
    r.ok = !r.value.empty();
    return r;
}

// Format official BNR gold price (XAU in RON/gram, plus per troy oz and EUR/gram when EUR present).
inline std::string FormatBnrGold(const std::string& xml) {
    auto xau = ParseBnrRate(xml, "XAU");
    if (!xau.ok)
        return {};
    double ron_per_g = std::atof(xau.value.c_str());
    if (ron_per_g <= 0.0)
        return {};
    double ron_per_oz = ron_per_g * 31.1034768;
    auto eur = ParseBnrRate(xml, "EUR");
    double eur_rate = eur.ok ? std::atof(eur.value.c_str()) : 0.0;

    char buf[320];
    if (eur_rate > 0.0) {
        std::snprintf(
            buf, sizeof(buf),
            "Curs oficial BNR aur (%s): %.2f lei pe gram (%.2f euro/gram, %.2f lei pe uncie troy).",
            xau.date.empty() ? "azi" : xau.date.c_str(), ron_per_g, ron_per_g / eur_rate,
            ron_per_oz);
    } else {
        std::snprintf(buf, sizeof(buf),
                      "Curs oficial BNR aur (%s): %.2f lei pe gram (%.2f lei pe uncie troy).",
                      xau.date.empty() ? "azi" : xau.date.c_str(), ron_per_g, ron_per_oz);
    }
    return std::string(buf);
}

// Parse Digi24 / standard Romanian RSS 2.0 XML into numbered headlines + short summaries.
inline std::string ParseRssHeadlines(const std::string& xml, int max_items = 6) {
    std::string out;
    size_t pos = 0;
    for (int n = 0; n < max_items; ++n) {
        size_t item = xml.find("<item>", pos);
        if (item == std::string::npos)
            break;
        size_t item_end = xml.find("</item>", item);
        if (item_end == std::string::npos)
            item_end = xml.size();
        std::string chunk = xml.substr(item, item_end - item);
        std::string title = CleanText(Between(chunk, "<title>", "</title>"));
        std::string desc = CleanText(Between(chunk, "<description>", "</description>"));
        TruncateUtf8(desc, 220);
        if (title.empty()) {
            pos = item_end;
            continue;
        }
        out += std::to_string(n + 1) + ". " + title + (desc.empty() ? "" : " - " + desc) + "\n";
        pos = item_end;
    }
    return out;
}

struct BvbIndex {
    std::string name;
    std::string value;
    std::string change;
    std::string date;
    bool ok = false;
};

// Parse https://m.bvb.ro/FinancialInstruments/Indices/IndicesProfiles?i=<INDEX>
inline BvbIndex ParseBvbIndex(const std::string& html, const std::string& name) {
    BvbIndex idx;
    idx.name = name;
    size_t p = html.find("index-perChange");
    if (p == std::string::npos)
        return idx;
    size_t start = p > 500 ? p - 500 : 0;
    std::string before = html.substr(start, p - start);
    idx.value = CleanText(Between(before, "<div class=\"value pBot10\"><b>", "</b>"));
    idx.date = CleanText(Between(before, "<div class=\"date small\">", "</div>"));

    size_t gt = html.find('>', p);
    if (gt != std::string::npos) {
        size_t lt = html.find('<', gt + 1);
        if (lt != std::string::npos) {
            idx.change = CleanText(html.substr(gt + 1, lt - gt - 1));
        }
    }
    idx.ok = !idx.value.empty();
    return idx;
}

// Parse https://m.bvb.ro/ single-page IndexC('[{"I":"BET","V":34523.85,"P":1.22},...]') payload.
// Fetches all key BVB indices in a single HTTPS request instead of 3 sequential profile pages.
inline std::vector<BvbIndex> ParseBvbHomeIndices(const std::string& html) {
    std::vector<BvbIndex> out;
    std::string arr = Between(html, "IndexC('", "')");
    if (arr.empty())
        return out;
    size_t pos = 0;
    while ((pos = arr.find("{\"I\":\"", pos)) != std::string::npos) {
        size_t end = arr.find('}', pos);
        if (end == std::string::npos)
            break;
        std::string obj = arr.substr(pos, end - pos + 1);
        BvbIndex idx;
        idx.name = Between(obj, "\"I\":\"", "\"");
        std::string v = Between(obj, "\"V\":", ",");
        std::string p = Between(obj, "\"P\":", "}");
        if (!idx.name.empty() && !v.empty()) {
            double dv = std::atof(v.c_str());
            double dp = std::atof(p.c_str());
            char vbuf[32], pbuf[32];
            std::snprintf(vbuf, sizeof(vbuf), "%.2f", dv);
            std::snprintf(pbuf, sizeof(pbuf), "%.2f%%", dp);
            idx.value = vbuf;
            idx.change = pbuf;
            idx.ok = true;
            out.push_back(std::move(idx));
        }
        pos = end + 1;
    }
    return out;
}

struct LotoResult {
    std::string heading;
    std::string numbers;
    bool ok = false;
};

// Parse https://www.loto49.ro/extragere-loto.php (and rezultate-joker/loto5din40/noroc.php).
inline LotoResult ParseLoto49(const std::string& html) {
    LotoResult res;
    size_t pos = 0;
    while ((pos = html.find("<h2>Rezultate Tragerea ", pos)) != std::string::npos) {
        size_t h_end = html.find("</h2>", pos);
        if (h_end == std::string::npos)
            break;
        std::string heading = CleanText(html.substr(pos + 4, h_end - (pos + 4)));
        std::string tail = html.substr(h_end + 5, 256);
        std::string nums = CleanText(Between(tail, "<strong>", "</strong>"));
        if (!nums.empty()) {
            res.heading = heading;
            res.numbers = nums;
            res.ok = true;
            return res;
        }
        pos = h_end + 5;
    }
    return res;
}

// Major fixed Romanian national & Orthodox holidays for the resting screen date line.
inline const char* FixedHoliday(int day, int month) {
    switch (month * 100 + day) {
        case 101: return "Anul Nou";
        case 102: return "Anul Nou";
        case 106: return "Boboteaza";
        case 107: return "Sfântul Ion";
        case 124: return "Unirea Principatelor";
        case 301: return "Mărțișor";
        case 308: return "Ziua Femeii";
        case 501: return "Ziua Muncii";
        case 601: return "Ziua Copilului";
        case 815: return "Sfânta Maria";
        case 1130: return "Sfântul Andrei";
        case 1201: return "Ziua Națională";
        case 1206: return "Sfântul Nicolae";
        case 1224: return "Ajunul Crăciunului";
        case 1225: return "Crăciunul";
        case 1226: return "Crăciunul";
        case 1227: return "Sfântul Ștefan";
        default: return nullptr;
    }
}

}  // namespace assistant::ro
