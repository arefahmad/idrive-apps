// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Robert Nisipeanu
/* Host test of where Apple's own card sits (phone_card_setting.h): left_small
 * by default; the configuration's place; an invalid one left_small with a
 * warning; the app's choice kept across a restart and winning over the
 * configuration's, a state file that does not read ignored; the three safe
 * areas; the file libwocpatch.so reads, written whole, readable by carplay,
 * not written again while it is as wanted, written again when it changed or
 * was removed, tried again when its folder could not be written to; and the
 * geometry: in each place the card (the phone puts it at the safe area's left
 * edge, as wide as the safe area, 30 px below its top, 144 px high, its ends
 * round: measured in the owner's photo of the cluster) and the position arrow
 * (at the safe area's bottom edge, 34 px right of its middle) lie inside the
 * outline of the map between BMW's gauges, left_small and left with the room
 * the middle one has, and a card further left would be behind the gauge. */
#include <sys/stat.h>
#include <unistd.h>

#include <cmath>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "phone_card_setting.h"
#include "check.h"

using namespace woc;

static std::string slurp(const std::string &path)
{
    std::ifstream f(path);
    std::stringstream ss;
    ss << f.rdbuf();
    return ss.str();
}

/* The outline of BMW's map between the gauges in cluster pixels (the 1920x720
 * panel), the half to the left of the middle and its mirror: apps/aref_eta/
 * eta/fullmap.js, geo().CLOSED, from the owner's photo. */
struct Outline {
    std::vector<std::pair<double, double>> p;
    Outline()
    {
        const double left[][2] = {{700, 200}, {640, 200}, {596, 206}, {520, 285}, {434, 388}, {455, 470}, {478, 540}, {495, 594}, {700, 598}};
        for (const auto &q : left)
            p.push_back({q[0], q[1]});
        for (int i = 8; i >= 0; i--)
            p.push_back({1920 - left[i][0], left[i][1]});
    }
    /* Distance inside the outline (negative outside). */
    double inside(double x, double y) const
    {
        double best = 1e9;
        bool in = false;
        for (size_t i = 0, j = p.size() - 1; i < p.size(); j = i++) {
            const double ax = p[j].first, ay = p[j].second, bx = p[i].first, by = p[i].second, dx = bx - ax, dy = by - ay,
                         l = dx * dx + dy * dy;
            const double t = l > 0 ? std::fmax(0, std::fmin(1, ((x - ax) * dx + (y - ay) * dy) / l)) : 0;
            best = std::fmin(best, std::hypot(x - ax - t * dx, y - ay - t * dy));
            if ((ay > y) != (by > y) && x < ax + (y - ay) * dx / dy)
                in = !in;
        }
        return in ? best : -best;
    }
};

/* How far inside the outline the card is at its closest: a card at sx (the
 * map slot's pixels; the slot is at 416,120 of the panel), sw wide. */
static double card_room(const Outline &o, unsigned sx, unsigned sw)
{
    const double x0 = 416 + sx, y0 = 120 + 72 + 30, w = sw, h = 144, r = h / 2;
    double room = 1e9;
    for (int a = 0; a <= 180; a += 3) {
        const double t = M_PI / 2 + a * M_PI / 180;
        room = std::fmin(room, o.inside(x0 + r + r * std::cos(t), y0 + r - r * std::sin(t)));
        room = std::fmin(room, o.inside(x0 + w - r - r * std::cos(t), y0 + r - r * std::sin(t)));
    }
    for (double k = 0; k <= w - 2 * r; k += 6) {
        room = std::fmin(room, o.inside(x0 + r + k, y0));
        room = std::fmin(room, o.inside(x0 + r + k, y0 + h));
    }
    return room;
}

int main()
{
    const std::string dir = "/tmp/woc-phone-card-test-" + std::to_string(getpid());
    mkdir(dir.c_str(), 0755);
    const std::string state = dir + "/state.conf";

    ok("the configuration's left_small", PhoneCardSetting("left_small", state).place() == PhoneCardSetting::LeftSmall);
    ok("the configuration's middle and left", PhoneCardSetting("middle", state).place() == PhoneCardSetting::Middle &&
                                                  PhoneCardSetting("left", state).place() == PhoneCardSetting::Left);
    ok("another value in the configuration: top_half", PhoneCardSetting("centre", state).place() == PhoneCardSetting::TopHalf &&
                                                             PhoneCardSetting("", state).place() == PhoneCardSetting::TopHalf);
    {
        PhoneCardSetting s("left_small", state);
        ok("the control command's place: taken", s.set("middle") && s.place() == PhoneCardSetting::Middle && std::string(s.name()) == "middle");
        ok("another place: refused, nothing changed", !s.set("right") && !s.set("") && !s.set("Middle") && s.place() == PhoneCardSetting::Middle);
    }
    ok("after a restart: kept, over the configuration's", PhoneCardSetting("left_small", state).place() == PhoneCardSetting::Middle);
    {
        PhoneCardSetting s("left_small", state);
        ok("another choice", s.set("left") && s.place() == PhoneCardSetting::Left);
    }
    ok("after a restart: left", PhoneCardSetting("middle", state).place() == PhoneCardSetting::Left);
    std::ofstream(state) << "phone_card = sideways\n";
    ok("a saved place that is none: the configuration's", PhoneCardSetting("middle", state).place() == PhoneCardSetting::Middle);
    std::ofstream(state) << "garbage\n";
    ok("a state file without the place: the configuration's", PhoneCardSetting("left", state).place() == PhoneCardSetting::Left);
    {
        PhoneCardSetting s("middle", "/nonexistent-dir/state.conf");
        ok("a state file that cannot be written: the choice still in effect", s.set("left_small") && s.place() == PhoneCardSetting::LeftSmall);
    }

    const auto same = [](PhoneCardSetting::Safe s, unsigned w, unsigned h, unsigned x, unsigned y) {
        return s.w == w && s.h == h && s.x == x && s.y == y;
    };
    ok("the safe areas: middle 504x368 at 286,72 (as it always was), left 504x368 at 168,72, left_small 360x368 at 168,72",
       same(PhoneCardSetting::safe_of(PhoneCardSetting::Middle), 504, 368, 286, 72) &&
           same(PhoneCardSetting::safe_of(PhoneCardSetting::Left), 504, 368, 168, 72) &&
           same(PhoneCardSetting::safe_of(PhoneCardSetting::LeftSmall), 360, 368, 168, 72));
    ok("at the top: half as wide and as wide as ever, the bottom edge where it was",
       same(PhoneCardSetting::safe_of(PhoneCardSetting::TopHalf), 252, 433, 418, 7) && same(PhoneCardSetting::safe_of(PhoneCardSetting::Top), 504, 433, 286, 7) &&
           PhoneCardSetting("top_half", state).set("top") && PhoneCardSetting("middle", state).place() == PhoneCardSetting::Top);
    std::ofstream(state) << "garbage\n";
    ok("the file's text", PhoneCardSetting::file_text(PhoneCardSetting::LeftSmall) ==
                              "wocphonecard 1\nplace left_small\nsafe 360 368 168 72\nend\n" &&
                              PhoneCardSetting::file_text(PhoneCardSetting::Middle) ==
                                  "wocphonecard 1\nplace middle\nsafe 504 368 286 72\nend\n");

    /* the file for libwocpatch.so */
    umask(077);
    PhoneCardSetting s("left_small", state);
    const std::string file = dir + "/phone_card";
    ok("published: written, whole, left_small's text", s.publish(dir, 1000) && slurp(file) == PhoneCardSetting::file_text(PhoneCardSetting::LeftSmall));
    struct stat st1, st2;
    stat(file.c_str(), &st1);
    ok("readable by carplay's group whatever the umask", (st1.st_mode & 0044) == 0044);
    ok("as wanted already: not written again", !s.publish(dir, 2000) && !s.publish(dir, 5000));
    stat(file.c_str(), &st2);
    ok("(the same file)", st1.st_ino == st2.st_ino);
    s.set("left");
    ok("a new place: written", s.publish(dir, 6000) && slurp(file) == PhoneCardSetting::file_text(PhoneCardSetting::Left));
    unlink(file.c_str());
    ok("removed: not looked for within 10 s", !s.publish(dir, 9000) && access(file.c_str(), F_OK) != 0);
    ok("removed: written again after that", s.publish(dir, 17000) && slurp(file) == PhoneCardSetting::file_text(PhoneCardSetting::Left));
    PhoneCardSetting t("middle", state);
    ok("a folder that cannot be written to: false, tried again each time", !t.publish("/nonexistent-dir", 1) && !t.publish("/nonexistent-dir", 2));
    ok("then written once it can be", t.publish(dir, 3) && slurp(file) == PhoneCardSetting::file_text(PhoneCardSetting::Left));

    /* the shipped configuration */
    std::ifstream conf("waze-on-cluster.conf");
    std::string line, shipped, state_key;
    while (std::getline(conf, line)) {
        if (line.compare(0, 13, "phone_card = ") == 0)
            shipped = line.substr(13);
        if (line.compare(0, 24, "phone_card_state_file = ") == 0)
            state_key = line.substr(24);
    }
    ok("shipped: phone_card = top_half, its state file beside the turn card's",
       shipped == "top_half" && state_key == "/var/opt/waze-on-cluster/state/phone-card.state.conf");

    /* the geometry against the outline */
    const Outline o;
    ok("the outline: the middle of the cluster is inside, a gauge outside", o.inside(960, 400) > 100 && o.inside(1500, 300) < 0);
    const double middle = card_room(o, 286, 504), left = card_room(o, 168, 504), small = card_room(o, 168, 360);
    ok("the card in the middle (as it is) has 22 px to the outline; at the left corner, wide or narrow, as much",
       std::fabs(middle - 22) < 1 && left >= middle - 1 && small >= middle - 1);
    ok("a card 30 px further left would be behind the gauge (its room under 12 px)", card_room(o, 138, 360) < 12);
    ok("the card on its way left: at 146 the room is 16 px, the least the places keep", std::fabs(card_room(o, 146, 360) - 16) < 1 &&
                                                                                          PhoneCardSetting::safe_of(PhoneCardSetting::Left).x >= 146);
    bool arrow = true, inside_slot = true;
    for (PhoneCardSetting::Place p : {PhoneCardSetting::Middle, PhoneCardSetting::Left, PhoneCardSetting::LeftSmall, PhoneCardSetting::TopHalf, PhoneCardSetting::Top}) {
        const PhoneCardSetting::Safe a = PhoneCardSetting::safe_of(p);
        /* the arrow, 34 px right of the safe area's middle, at its bottom edge */
        arrow = arrow && o.inside(416 + a.x + a.w / 2.0 + 34, 120 + a.y + a.h) >= 30 && o.inside(416 + a.x + a.w / 2.0, 120 + a.y + a.h) >= 30;
        inside_slot = inside_slot && a.x + a.w <= 1088 && a.y + a.h <= 480;
    }
    ok("the position arrow stays inside the outline, 30 px or more, in each place", arrow);
    ok("each safe area lies inside the 1088x480 map", inside_slot);

    unlink(file.c_str());
    unlink((file + ".tmp").c_str());
    unlink(state.c_str());
    rmdir(dir.c_str());
    std::printf(failures ? "%d FAILED\n" : "all ok\n", failures);
    return failures ? 1 : 0;
}
