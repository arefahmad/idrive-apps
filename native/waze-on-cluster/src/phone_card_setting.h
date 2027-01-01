// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Robert Nisipeanu
/* Where Apple's own direction card sits on the cluster map: the safe area of
 * `woc/phone`, CarPlay's page with its card (PATCH.md "Safe area"). The
 * phone draws the card, and sizes and places it by the safe area it is
 * given: its left edge at the safe area's left edge, as wide as the safe
 * area, 30 px below its top (measured in a photo of the cluster, a card 144
 * px high at 504 wide). The phone also puts its position arrow at the
 * safe area's bottom edge. Only the safe area is ours to set; the card's
 * look, height, text, and what it leaves out when it is narrower are the
 * phone's.
 *
 * The places, in the 1088x480 map's pixels (the bottom edge, where the
 * arrow is, the same in each):
 *   middle      504x368 at 286,72  the part the gauges leave, as it always was
 *   left        504x368 at 168,72  the same card at the left corner
 *   left_small  360x368 at 168,72  a narrower card at the left corner
 *   top_half    252x433 at 418,7   half as wide, up at the map's top edge
 *   top         504x433 at 286,7   as wide as it was, up there
 * The map's top edge shows from about y 25 on (a photo of the cluster), so a
 * card 30 px below 7 clears it. 168 puts the card's left end 22 px inside the visible outline of the map
 * between BMW's gauges (the one the full view uses, from the owner's photo),
 * as far as the card's top edge is from the outline's top: a card tucked
 * behind the left gauge needs less than 146. The position arrow stays 38 px
 * inside the outline in each (its bottom clearance, which is the same).
 *
 * The choice: `phone_card` in the configuration (top_half by default) or,
 * once the app or a control command {"cmd":"phone_card","place":...} has
 * chosen, the state file beside it; the state file wins and lasts across
 * restarts. The render writes it to <layouts folder>/phone_card for
 * libwocpatch.so in carplay, which declares the phone's areas from it (the
 * next time carplay hands Cinemo its info while no phone session runs: at
 * once with the phone not connected, else at the next phone connection):
 *
 *   wocphonecard 1
 *   place left_small
 *   safe 360 368 168 72
 *   end
 *
 * A file that is missing or does not read leaves 504x368 at 286,72. The file
 * is written whole and renamed into place; one that cannot be written is
 * said once and tried again. */
#ifndef WOC_PHONE_CARD_SETTING_H
#define WOC_PHONE_CARD_SETTING_H

#include <stdint.h>
#include <string>

namespace woc {

class PhoneCardSetting {
public:
    enum Place { Middle, Left, LeftSmall, TopHalf, Top };
    struct Safe {
        uint32_t w, h, x, y;
    };
    /* The file's name in the layouts folder. */
    static const char *const kFile;

    /* conf: phone_card's value; state_path: the app's choice. */
    PhoneCardSetting(const std::string &conf, const std::string &state_path);
    Place place() const { return place_; }
    const char *name() const { return name_of(place_); }
    Safe safe() const { return safe_of(place_); }
    /* The control command's value, a place's name: at once,
     * and saved. False for another value. */
    bool set(const std::string &value);

    static const char *name_of(Place p);
    static bool known(const std::string &value, Place *out);
    static Safe safe_of(Place p);
    /* What publish() writes. */
    static std::string file_text(Place p);
    /* The folder's file as this place wants it, when it is not so yet (or
     * not known to be: the first call, and every 10 s a file that was
     * removed). True when written. */
    bool publish(const std::string &dir, int64_t now_ms);

private:
    Place place_ = TopHalf;
    std::string path_, written_;
    bool failed_said_ = false;
    int64_t checked_ms_ = -1;
};

}  // namespace woc

#endif
