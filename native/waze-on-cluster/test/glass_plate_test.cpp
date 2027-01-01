// SPDX-License-Identifier: GPL-3.0-or-later
/* glass_plate.h: the tiny blurred picture's colours and blur, its edges, and
 * the shader the cluster compiles. */
#include "../src/glass_plate.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>

static int failures = 0;
static void ok(const char *what, bool pass)
{
    std::printf("%s %s\n", pass ? "ok  " : "FAIL", what);
    failures += !pass;
}

int main()
{
    using namespace woc;
    ok("a layout named <owner>/glass asks for a plate, no other", glass_layout("aref_hub/glass") && !glass_layout("aref_hub/full") &&
                                                                     !glass_layout("/glass") && !glass_layout("glass") && !glass_layout(""));
    const unsigned W = 1000, H = 584;
    std::vector<uint8_t> a((size_t)W * (H + H / 2), 128), px;
    for (size_t i = 0; i < (size_t)W * H; i++)
        a[i] = 90;
    ok("a flat grey map: the same grey", glass_picture(a, W, H, 242, 494, 506, 72, &px) && px.size() == kGlassW * kGlassH * 4 &&
                                             px[0] == 90 && px[1] == 90 && px[2] == 90 && px[3] == 255 && px[px.size() - 2] == 90);
    /* a white line 14 px wide straight down, at x 500 */
    for (unsigned y = 0; y < H; y++)
        for (unsigned x = 493; x < 507; x++)
            a[(size_t)y * W + x] = 250;
    glass_picture(a, W, H, 242, 494, 506, 72, &px);
    const unsigned row = kGlassH / 2;
    int peak = 0, at = 0, wide = 0;
    for (unsigned x = 0; x < kGlassW; x++)
        if (px[(row * kGlassW + x) * 4] > peak)
            peak = px[(row * kGlassW + x) * 4], at = (int)x;
    for (unsigned x = 0; x < kGlassW; x++)
        wide += px[(row * kGlassW + x) * 4] > (peak + 90) / 2;
    const double step = (506 + 2 * kGlassPad) / (double)kGlassW;
    ok("a 14 px line: where it is, spread over 30-60 px", std::fabs((at + .5) * step + 242 - kGlassPad - 500) < step && wide * step >= 30 && wide * step <= 60);
    ok("past the picture's bottom its edge goes on", glass_picture(a, W, H, 242, 560, 506, 72, &px) && px[(kGlassH - 1) * kGlassW * 4] == 90);
    {   /* the strip for a plate below the map: the picture's last rows, x 30-70 % */
        const unsigned w = 1088, h = 480;
        std::vector<uint8_t> m((size_t)w * (h + h / 2), 128), s;
        for (size_t i = 0; i < (size_t)w * h; i++)
            m[i] = i / w >= 452 ? 90 : 10;                  /* only the last 28 rows are light */
        for (unsigned y = 452; y < h; y++)
            for (unsigned x = 537; x < 551; x++)
                m[(size_t)y * w + x] = 250;                 /* the route, in the middle */
        const bool fits = glass_strip(m, w, h, &s);
        const int mid = s[(8 * kGlassW + kGlassW / 2) * 4], left = s[(8 * kGlassW + 2) * 4];
        ok("the map's bottom edge: its own rows alone, the route in the middle", fits && s.size() == kGlassW * kGlassH * 4 && left >= 84 && left <= 91 && mid > left + 20);
        ok("no strip of a picture that is none", !glass_strip(m, w, h + 2, &s));
    }
    ok("sizes that do not fit: nothing", !glass_picture(a, W, H + 2, 0, 0, 506, 72, &px) && !glass_picture(a, W, H, 0, 0, 0, 72, &px));
    /* blue: U up */
    for (size_t i = (size_t)W * H; i < a.size(); i++)
        a[i] = (i % W) < W / 2 ? 200 : 100;
    glass_picture(a, W, H, 20, 100, 400, 72, &px);
    ok("its colours are the map's (full-range BT.601)", px[0] == 51 && px[1] == 85 && px[2] == 218);
    const std::string fs = glass_shader(506, 72);
    ok("the shader: whole, version 100 first", fs.compare(0, 13, "#version 100\n") == 0 && fs.back() == '\n' && fs.find("nan") == std::string::npos);
    if (std::system("command -v glslangValidator >/dev/null 2>&1") == 0) {
        std::ofstream("/tmp/woc-glass-test.frag") << fs;
        ok("the shader compiles", std::system("glslangValidator /tmp/woc-glass-test.frag >/dev/null") == 0);
    }
    std::printf(failures ? "%d FAILED\n" : "all ok\n", failures);
    return failures ? 1 : 0;
}
