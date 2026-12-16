#pragma once
// Layout and editing rules of the on-screen keyboard for the 412x412 round display.
// No device headers here, so the rules are tested on the host (firmware/tests/test_keyboard.cc).
#include <algorithm>
#include <cstddef>
#include <string>
#include <vector>

namespace assistant::kb {

enum Code : char { kShift = 1, kBackspace = 2, kMode = 3, kDone = 4 };
enum Page { kLower = 0, kUpper = 1, kDigits = 2, kSymbols = 3 };

struct Key {
    int x, y, w, h;
    char code;
};

constexpr int kScreen = 412;
constexpr int kKeyW = 37, kKeyH = 48;
constexpr int kTop = 122;  // the typed text sits above this line
constexpr int kWideW = 46;
constexpr size_t kMaxLength = 64;
constexpr size_t kMinPassword = 8;  // WPA passwords are 8 to 64 characters

inline const char* const* RowsOf(int page) {
    static const char* const lower[] = {"qwertyuiop", "asdfghjkl", "zxcvbnm"};
    static const char* const upper[] = {"QWERTYUIOP", "ASDFGHJKL", "ZXCVBNM"};
    static const char* const digits[] = {"1234567890", "@#$%&*-+=", "!?/:;'\""};
    static const char* const symbols[] = {"()[]{}<>,_", "^~`|\\", ""};
    switch (page) {
        case kUpper:
            return upper;
        case kDigits:
            return digits;
        case kSymbols:
            return symbols;
        default:
            return lower;
    }
}

inline int Top(int screen_width, int screen_height) {
    return screen_height > screen_width * 2 ? 136 : kTop;
}

inline std::vector<Key> Layout(int page, int screen_width = kScreen, int screen_height = kScreen) {
    std::vector<Key> keys;
    auto rows = RowsOf(page);
    const int top = Top(screen_width, screen_height);

    if (screen_width < 240) {
        // Narrow portrait panel (e.g. 172x640): use 5 wide columns so each key fits 24 px glyphs
        // and a human finger (~32x54 px per key) instead of cramming 10 keys into 16 px each.
        constexpr int kCols = 5;
        const int key_w = std::max(28, (screen_width - 12) / kCols);
        const int total_w = key_w * kCols;
        const int left = (screen_width - total_w) / 2;
        const int key_h = 54;

        std::string chars;
        for (int r = 0; r < 3; ++r) {
            chars += rows[r];
        }

        int row_idx = 0;
        size_t pos = 0;
        while (pos + kCols <= chars.size()) {
            const int y = top + row_idx * key_h;
            for (int c = 0; c < kCols; ++c) {
                keys.push_back({left + c * key_w, y, key_w, key_h, chars[pos++]});
            }
            ++row_idx;
        }

        // Shift + any remaining characters (1 on 26-char pages, 0 on 15-char symbol page) + Del.
        const int rem = static_cast<int>(chars.size() - pos);
        const int shift_y = top + row_idx * key_h;
        if (rem > 0) {
            const int rem_w = rem == 1 ? std::max(key_w, total_w - 2 * 56) : rem * key_w;
            const int side_w = (total_w - rem_w) / 2;
            const int right_w = total_w - side_w - rem_w;
            keys.push_back({left, shift_y, side_w, key_h, kShift});
            int x = left + side_w;
            const int each_w = rem_w / rem;
            for (int i = 0; i < rem; ++i) {
                const int w = (i == rem - 1) ? (rem_w - each_w * i) : each_w;
                keys.push_back({x, shift_y, w, key_h, chars[pos++]});
                x += w;
            }
            keys.push_back({left + side_w + rem_w, shift_y, right_w, key_h, kBackspace});
        } else {
            const int half = total_w / 2;
            keys.push_back({left, shift_y, half, key_h, kShift});
            keys.push_back({left + half, shift_y, total_w - half, key_h, kBackspace});
        }
        ++row_idx;

        const int action_y = top + row_idx * key_h;
        const int mode_w = total_w * 28 / 100;
        const int space_w = total_w * 28 / 100;
        const int dot_w = total_w * 18 / 100;
        const int done_w = total_w - mode_w - space_w - dot_w;
        int x = left;
        keys.push_back({x, action_y, mode_w, key_h, kMode});
        x += mode_w;
        keys.push_back({x, action_y, space_w, key_h, ' '});
        x += space_w;
        keys.push_back({x, action_y, dot_w, key_h, '.'});
        x += dot_w;
        keys.push_back({x, action_y, done_w, key_h, kDone});
        return keys;
    }

    // Keep the original 412x412 Watcher keyboard geometry unchanged.
    const int key_w = std::max(14, std::min(kKeyW, (screen_width - 8) / 10));
    const int key_h = kKeyH;
    const int wide_w = std::max(18, key_w * 5 / 4);
    for (int r = 0; r < 3; ++r) {
        const std::string row = rows[r];
        const int y = top + r * key_h;
        const int width = static_cast<int>(row.size()) * key_w;
        if (r == 2) {
            const int all = 7 * key_w + 2 * wide_w;
            const int left = (screen_width - all) / 2;
            keys.push_back({left, y, wide_w, key_h, kShift});
            int x = (screen_width - width) / 2;
            for (char c : row) {
                keys.push_back({x, y, key_w, key_h, c});
                x += key_w;
            }
            keys.push_back({left + all - wide_w, y, wide_w, key_h, kBackspace});
        } else {
            int x = (screen_width - width) / 2;
            for (char c : row) {
                keys.push_back({x, y, key_w, key_h, c});
                x += key_w;
            }
        }
    }
    const int y = top + 3 * key_h;
    int x = (screen_width - 320) / 2;
    keys.push_back({x, y, 70, key_h, kMode});
    keys.push_back({x + 70, y, 140, key_h, ' '});
    keys.push_back({x + 210, y, 40, key_h, '.'});
    keys.push_back({x + 250, y, 70, key_h, kDone});
    return keys;
}

// The key closest to a touch, so a finger that lands between two keys still types one of them.
// Returns -1 for a touch well away from the keyboard.
inline int NearestKey(const std::vector<Key>& keys, int x, int y) {
    constexpr int kReach = 30;
    int best = -1, best_distance = kReach * kReach + 1;
    for (size_t i = 0; i < keys.size(); ++i) {
        const Key& k = keys[i];
        const int dx = x < k.x ? k.x - x : (x >= k.x + k.w ? x - (k.x + k.w - 1) : 0);
        const int dy = y < k.y ? k.y - y : (y >= k.y + k.h ? y - (k.y + k.h - 1) : 0);
        const int distance = dx * dx + dy * dy;
        if (distance < best_distance) {
            best_distance = distance;
            best = static_cast<int>(i);
        }
    }
    return best;
}

inline std::string KeyLabel(const Key& key, int page) {
    switch (key.code) {
        case kShift:
            return page == kDigits ? "#+=" : (page == kSymbols ? "123" : "Aa");
        case kBackspace:
            return "<-";
        case kMode:
            return page == kLower || page == kUpper ? "123" : "abc";
        case kDone:
            return "OK";
        case ' ':
            return "";
        default:
            return std::string(1, key.code);
    }
}

inline bool IsValidPassword(const std::string& text) {
    return text.size() >= kMinPassword && text.size() <= kMaxLength;
}

struct Editor {
    std::string text;
    int page = kLower;

    // Returns true when the key finishes the input with a valid text.
    bool Press(char code) {
        switch (code) {
            case kShift:
                if (page == kLower || page == kUpper)
                    page = page == kLower ? kUpper : kLower;
                else
                    page = page == kDigits ? kSymbols : kDigits;
                return false;
            case kMode:
                page = page == kLower || page == kUpper ? kDigits : kLower;
                return false;
            case kBackspace:
                if (!text.empty())
                    text.pop_back();
                return false;
            case kDone:
                return IsValidPassword(text);
            default:
                if (text.size() < kMaxLength)
                    text.push_back(code);
                if (page == kUpper)
                    page = kLower;  // a capital is for one letter, as on a phone
                return false;
        }
    }
};

}  // namespace assistant::kb
