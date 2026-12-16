#pragma once
// Pure AXS15231B touch frame decoder and hold-state filter for Waveshare 3.49 V2 (172x640).
// No ESP-IDF or LVGL headers so the protocol quirks are tested on the host.
#include <cstdint>

namespace assistant {

struct Axs15231bSample {
    enum class Transition { kNone, kDown, kMove, kUp };
    bool pressed = false;
    int x = 0;
    int y = 0;
    Transition transition = Transition::kNone;
};

class Axs15231bTouchTracker {
public:
    Axs15231bTouchTracker(int display_width = 172, int display_height = 640,
                          int64_t idle_hold_us = 80000, int64_t move_emit_interval_us = 25000)
        : width_(display_width),
          height_(display_height),
          idle_hold_us_(idle_hold_us),
          move_emit_interval_us_(move_emit_interval_us) {}

    // Process one 32-byte AXS15231B read response at timestamp now_us.
    // The controller reports fresh frames every ~30 ms and fills all bytes with 0xD3
    // between reports. Bits 7:6 of buff[2] equal 1 on a finger-up (lift) event.
    // Raw X spans the long axis (height) from bottom to top; raw Y spans the short axis (width).
    Axs15231bSample Update(bool read_ok, const uint8_t* buff, int64_t now_us) {
        bool fresh = false;
        if (read_ok && buff != nullptr) {
            for (int i = 0; i < 14; ++i) {
                if (buff[i] != 0xD3) {
                    fresh = true;
                    break;
                }
            }
        }

        const bool prev_down = down_;
        const int prev_x = last_x_;
        const int prev_y = last_y_;

        if (fresh) {
            const uint8_t points = buff[1];
            const uint8_t event_bits = (buff[2] >> 6) & 0x03;
            down_ = points > 0 && points < 5 && event_bits != 1;
            if (down_) {
                int raw_x = ((static_cast<int>(buff[2]) & 0x0F) << 8) | static_cast<int>(buff[3]);
                int raw_y = ((static_cast<int>(buff[4]) & 0x0F) << 8) | static_cast<int>(buff[5]);
                if (raw_x >= height_)
                    raw_x = height_ - 1;
                if (raw_y >= width_)
                    raw_y = width_ - 1;
                last_x_ = raw_y;
                last_y_ = height_ - 1 - raw_x;
            }
            last_fresh_us_ = now_us;
        } else if (down_ && now_us - last_fresh_us_ > idle_hold_us_) {
            down_ = false;
        }

        Axs15231bSample out;
        out.pressed = down_;
        out.x = last_x_;
        out.y = last_y_;

        if (!prev_down && down_) {
            out.transition = Axs15231bSample::Transition::kDown;
            last_emit_us_ = now_us;
        } else if (prev_down && !down_) {
            out.transition = Axs15231bSample::Transition::kUp;
            last_emit_us_ = now_us;
        } else if (down_) {
            const bool moved = (last_x_ != prev_x) || (last_y_ != prev_y);
            if (moved || (now_us - last_emit_us_ >= move_emit_interval_us_)) {
                out.transition = Axs15231bSample::Transition::kMove;
                last_emit_us_ = now_us;
            }
        }
        return out;
    }

private:
    int width_;
    int height_;
    int64_t idle_hold_us_;
    int64_t move_emit_interval_us_;
    bool down_ = false;
    int last_x_ = 0;
    int last_y_ = 0;
    int64_t last_fresh_us_ = 0;
    int64_t last_emit_us_ = 0;
};

}  // namespace assistant
