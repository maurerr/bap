#pragma once
// Pure C++17 parsers & provider resolution for on-device web search (Exa.ai, Tavily, Brave
// Search, plus keyless Wikipedia and Google News RSS fallback). Zero ESP-IDF dependencies so every
// parser is unit-tested on the host.
#include <cctype>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <vector>

#include "ro_parsers.h"

namespace assistant::web_search {

// Resolve effective search backend: "exa" (default), "tavily", "brave", or "free" (keyless fallback).
inline std::string ResolveProvider(const std::string& configured, const std::string& api_key) {
    std::string p = configured;
    for (char& c : p)
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    if (p == "free" || api_key.empty())
        return "free";
    if (p == "exa" || p == "tavily" || p == "brave")
        return p;
    // Auto-detect from well-known API key prefixes, defaulting to Exa.ai.
    if (api_key.rfind("tvly-", 0) == 0)
        return "tavily";
    if (api_key.rfind("BSA", 0) == 0)
        return "brave";
    return "exa";
}

// Escape a UTF-8 string for embedding inside a JSON string literal (without outer quotes).
inline std::string EscapeJson(const std::string& s) {
    std::string out;
    out.reserve(s.size() + 8);
    for (unsigned char c : s) {
        switch (c) {
            case '"':  out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\b': out += "\\b"; break;
            case '\f': out += "\\f"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (c < 0x20) {
                    char buf[8];
                    std::snprintf(buf, sizeof(buf), "\\u%04x", c);
                    out += buf;
                } else {
                    out.push_back(static_cast<char>(c));
                }
        }
    }
    return out;
}

inline void AppendUtf8(std::string& out, uint32_t cp) {
    if (cp < 0x80) {
        out.push_back(static_cast<char>(cp));
    } else if (cp < 0x800) {
        out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else if (cp < 0x10000) {
        out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else {
        out.push_back(static_cast<char>(0xF0 | (cp >> 18)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    }
}

inline int HexVal(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

// Parse a JSON string starting at opening quote `pos` (advances `end` past closing quote).
inline std::string ParseJsonStringAt(const std::string& json, size_t pos, size_t* end = nullptr) {
    if (pos >= json.size() || json[pos] != '"')
        return {};
    std::string out;
    size_t i = pos + 1;
    while (i < json.size()) {
        char c = json[i++];
        if (c == '"') {
            if (end)
                *end = i;
            return out;
        }
        if (c != '\\') {
            out.push_back(c);
            continue;
        }
        if (i >= json.size())
            break;
        char esc = json[i++];
        switch (esc) {
            case '"':  out.push_back('"'); break;
            case '\\': out.push_back('\\'); break;
            case '/':  out.push_back('/'); break;
            case 'b':  out.push_back('\b'); break;
            case 'f':  out.push_back('\f'); break;
            case 'n':  out.push_back('\n'); break;
            case 'r':  out.push_back('\r'); break;
            case 't':  out.push_back('\t'); break;
            case 'u':
                if (i + 4 <= json.size()) {
                    int h0 = HexVal(json[i]), h1 = HexVal(json[i + 1]),
                        h2 = HexVal(json[i + 2]), h3 = HexVal(json[i + 3]);
                    if (h0 >= 0 && h1 >= 0 && h2 >= 0 && h3 >= 0) {
                        uint32_t cp = static_cast<uint32_t>((h0 << 12) | (h1 << 8) | (h2 << 4) | h3);
                        i += 4;
                        // Combine UTF-16 surrogate pair if present.
                        if (cp >= 0xD800 && cp <= 0xDBFF && i + 6 <= json.size() &&
                            json[i] == '\\' && json[i + 1] == 'u') {
                            int l0 = HexVal(json[i + 2]), l1 = HexVal(json[i + 3]),
                                l2 = HexVal(json[i + 4]), l3 = HexVal(json[i + 5]);
                            if (l0 >= 0 && l1 >= 0 && l2 >= 0 && l3 >= 0) {
                                uint32_t low = static_cast<uint32_t>((l0 << 12) | (l1 << 8) | (l2 << 4) | l3);
                                if (low >= 0xDC00 && low <= 0xDFFF) {
                                    cp = 0x10000 + (((cp - 0xD800) << 10) | (low - 0xDC00));
                                    i += 6;
                                }
                            }
                        }
                        AppendUtf8(out, cp);
                    }
                }
                break;
            default:
                out.push_back(esc);
                break;
        }
    }
    if (end)
        *end = i;
    return out;
}

// Skip one JSON value (string, object, array, number, bool, null) and return index past it.
inline size_t SkipJsonValue(const std::string& json, size_t pos) {
    while (pos < json.size() && std::isspace(static_cast<unsigned char>(json[pos])))
        ++pos;
    if (pos >= json.size())
        return pos;
    char c = json[pos];
    if (c == '"') {
        size_t end = pos;
        (void)ParseJsonStringAt(json, pos, &end);
        return end;
    }
    if (c == '{' || c == '[') {
        char open = c, close = (c == '{') ? '}' : ']';
        int depth = 0;
        bool in_str = false;
        while (pos < json.size()) {
            char ch = json[pos++];
            if (in_str) {
                if (ch == '\\' && pos < json.size())
                    ++pos;
                else if (ch == '"')
                    in_str = false;
            } else {
                if (ch == '"')
                    in_str = true;
                else if (ch == open)
                    ++depth;
                else if (ch == close && --depth == 0)
                    return pos;
            }
        }
        return pos;
    }
    while (pos < json.size() && json[pos] != ',' && json[pos] != '}' && json[pos] != ']' &&
           !std::isspace(static_cast<unsigned char>(json[pos])))
        ++pos;
    return pos;
}

// Find a direct child key's value slice inside a JSON object starting at `{` (depth 1).
inline std::string FindObjectFieldRaw(const std::string& json, size_t obj_start, const char* key) {
    size_t pos = obj_start;
    while (pos < json.size() && std::isspace(static_cast<unsigned char>(json[pos])))
        ++pos;
    if (pos >= json.size() || json[pos] != '{')
        return {};
    ++pos;
    while (pos < json.size()) {
        while (pos < json.size() &&
               (std::isspace(static_cast<unsigned char>(json[pos])) || json[pos] == ','))
            ++pos;
        if (pos >= json.size() || json[pos] == '}')
            break;
        if (json[pos] != '"')
            break;
        size_t after_key = pos;
        std::string k = ParseJsonStringAt(json, pos, &after_key);
        pos = after_key;
        while (pos < json.size() &&
               (std::isspace(static_cast<unsigned char>(json[pos])) || json[pos] == ':'))
            ++pos;
        size_t val_start = pos;
        size_t val_end = SkipJsonValue(json, val_start);
        if (k == key)
            return json.substr(val_start, val_end - val_start);
        pos = val_end;
    }
    return {};
}

inline std::string FindObjectString(const std::string& json, size_t obj_start, const char* key) {
    std::string raw = FindObjectFieldRaw(json, obj_start, key);
    if (raw.empty() || raw[0] != '"')
        return {};
    return ro::CleanText(ParseJsonStringAt(raw, 0));
}

// Extract direct object elements from a JSON array string starting at `[`.
inline std::vector<std::string> SplitJsonObjectArray(const std::string& arr, int max_items) {
    std::vector<std::string> out;
    size_t pos = 0;
    while (pos < arr.size() && std::isspace(static_cast<unsigned char>(arr[pos])))
        ++pos;
    if (pos >= arr.size() || arr[pos] != '[')
        return out;
    ++pos;
    while (pos < arr.size() && static_cast<int>(out.size()) < max_items) {
        while (pos < arr.size() &&
               (std::isspace(static_cast<unsigned char>(arr[pos])) || arr[pos] == ','))
            ++pos;
        if (pos >= arr.size() || arr[pos] == ']')
            break;
        size_t item_end = SkipJsonValue(arr, pos);
        if (arr[pos] == '{')
            out.push_back(arr.substr(pos, item_end - pos));
        pos = item_end;
    }
    return out;
}

// Parse Tavily POST /search response: {"answer":"...","results":[{"title":"...","content":"..."}]}.
inline std::string ParseTavilyJson(const std::string& json) {
    std::string out;
    std::string ans = FindObjectString(json, 0, "answer");
    if (!ans.empty()) {
        ro::TruncateUtf8(ans, 450);
        out += "Răspuns: " + ans + "\n";
    }
    std::string results = FindObjectFieldRaw(json, 0, "results");
    int n = 0;
    for (const auto& item : SplitJsonObjectArray(results, 4)) {
        std::string title = FindObjectString(item, 0, "title");
        std::string content = FindObjectString(item, 0, "content");
        ro::TruncateUtf8(content, 240);
        if (title.empty() && content.empty())
            continue;
        out += std::to_string(++n) + ". " + title;
        if (!content.empty())
            out += (title.empty() ? "" : " - ") + content;
        out += "\n";
    }
    return out;
}

// Extract direct string elements from a JSON array string starting at `[`.
inline std::vector<std::string> SplitJsonStringArray(const std::string& arr, int max_items) {
    std::vector<std::string> out;
    size_t pos = 0;
    while (pos < arr.size() && std::isspace(static_cast<unsigned char>(arr[pos])))
        ++pos;
    if (pos >= arr.size() || arr[pos] != '[')
        return out;
    ++pos;
    while (pos < arr.size() && static_cast<int>(out.size()) < max_items) {
        while (pos < arr.size() &&
               (std::isspace(static_cast<unsigned char>(arr[pos])) || arr[pos] == ','))
            ++pos;
        if (pos >= arr.size() || arr[pos] == ']')
            break;
        size_t item_end = SkipJsonValue(arr, pos);
        if (arr[pos] == '"') {
            std::string s = ro::CleanText(ParseJsonStringAt(arr, pos));
            if (!s.empty())
                out.push_back(std::move(s));
        }
        pos = item_end;
    }
    return out;
}

// Parse Exa.ai POST /search response:
//   {"results":[{"title":"...","url":"...","highlights":["..."],"text":"...","summary":"..."}]}
inline std::string ParseExaJson(const std::string& json) {
    std::string out;
    std::string results = FindObjectFieldRaw(json, 0, "results");
    int n = 0;
    for (const auto& item : SplitJsonObjectArray(results, 4)) {
        std::string title = FindObjectString(item, 0, "title");
        std::string snippet;
        std::string hl_raw = FindObjectFieldRaw(item, 0, "highlights");
        if (!hl_raw.empty() && hl_raw[0] == '[') {
            for (const auto& h : SplitJsonStringArray(hl_raw, 2)) {
                if (!snippet.empty())
                    snippet += " ";
                snippet += h;
            }
        }
        if (snippet.empty())
            snippet = FindObjectString(item, 0, "summary");
        if (snippet.empty())
            snippet = FindObjectString(item, 0, "text");
        ro::TruncateUtf8(snippet, 260);
        if (title.empty() && snippet.empty())
            continue;
        out += std::to_string(++n) + ". " + title;
        if (!snippet.empty())
            out += (title.empty() ? "" : " - ") + snippet;
        out += "\n";
    }
    return out;
}

// Parse Brave Search API GET /res/v1/web/search response.
inline std::string ParseBraveJson(const std::string& json) {
    std::string out;
    std::string web = FindObjectFieldRaw(json, 0, "web");
    if (web.empty() || web[0] != '{')
        return out;
    std::string results = FindObjectFieldRaw(web, 0, "results");
    int n = 0;
    for (const auto& item : SplitJsonObjectArray(results, 4)) {
        std::string title = FindObjectString(item, 0, "title");
        std::string desc = FindObjectString(item, 0, "description");
        ro::TruncateUtf8(desc, 220);
        if (title.empty() && desc.empty())
            continue;
        out += std::to_string(++n) + ". " + title;
        if (!desc.empty())
            out += (title.empty() ? "" : " - ") + desc;
        out += "\n";
    }
    return out;
}

// Parse Wikipedia action=query&list=search JSON response.
inline std::string ParseWikipediaSearchJson(const std::string& json) {
    std::string out;
    std::string q = FindObjectFieldRaw(json, 0, "query");
    if (q.empty() || q[0] != '{')
        return out;
    std::string results = FindObjectFieldRaw(q, 0, "search");
    int n = 0;
    for (const auto& item : SplitJsonObjectArray(results, 3)) {
        std::string title = FindObjectString(item, 0, "title");
        std::string snippet = FindObjectString(item, 0, "snippet");
        ro::TruncateUtf8(snippet, 220);
        if (title.empty())
            continue;
        out += std::to_string(++n) + ". " + title + (snippet.empty() ? "" : " - " + snippet) + "\n";
    }
    return out;
}

}  // namespace assistant::web_search
