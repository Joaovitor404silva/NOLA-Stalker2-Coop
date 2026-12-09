#pragma once
#include <string_view>
#include <vector>

namespace x0
{
    void ui_top(std::string_view id, std::string_view text, double secs = 0);
    void ui_top_clear(std::string_view id);
    // Plain coloured rectangles on screen for secs seconds (a simple icon). x, y, w, h in screen pixels, x measured from
    // the top centre of the screen; showing the same id again replaces the earlier set.
    struct UiBox
    {
        float x, y, w, h;
        float c[4];
    };
    void ui_boxes(std::string_view id, const std::vector<UiBox>& boxes, double secs);
    // The same boxes inside the NOLA message window, right of its title, tied to the ui_msg message msg (its id): shown
    // only while the window's text holds that message, not next to another NOLA message. Waits while msg is queued for
    // the window; when the window is not used for it (per-line widgets) or cannot be placed within 4 s, falls back to
    // ui_boxes; when msg is gone before it showed, shows nothing. The x/y of the boxes are only used relative to each
    // other here. Removed after secs or as soon as the window stops showing msg. Empty msg: any NOLA message (old use).
    void ui_boxes_title(std::string_view id, const std::vector<UiBox>& boxes, double secs, std::string_view msg = {});
}
