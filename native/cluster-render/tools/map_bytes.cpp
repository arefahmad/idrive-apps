/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Robert Nisipeanu */
/* How many bytes one update of a packed map costs, by how it is sent: the
 * direct blocks whole, the direct blocks as the change from the bank before
 * (MapUpload without its index), and the dictionary (MapUpload with it), for
 * a synthetic street map panned across the picture, at one or more sizes.
 *
 *   c++ -std=c++14 -O2 -Ikit -Isrc -o map_bytes tools/map_bytes.cpp src/map_upload.cpp \
 *       kit/block_pack.cpp kit/dirty_tiles.cpp kit/yuv_atlas.cpp -lpthread
 *   ./map_bytes 1088x480 1632x512 [frames [pixels per frame]]
 *
 * The map is a plan of streets, blocks of buildings, parks, water and
 * small labels, drawn once, 6 pictures wide, and seen through the frame as it
 * moves up and right a few pixels a frame, as it does driving, with a
 * route line and the car's arrow fixed on the frame. */
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "block_pack.h"
#include "dirty_tiles.h"
#include "map_upload.h"
#include "yuv_atlas.h"

namespace {

struct Rgb {
    uint8_t r, g, b;
};

uint32_t rng_state = 12345;
uint32_t rnd()
{
    rng_state = rng_state * 1664525u + 1013904223u;
    return rng_state >> 8;
}

struct World {
    int w, h;
    std::vector<Rgb> px;
    void rect(int x0, int y0, int x1, int y1, Rgb c)
    {
        for (int y = std::max(0, y0); y < std::min(h, y1); y++)
            for (int x = std::max(0, x0); x < std::min(w, x1); x++)
                px[(size_t)y * w + x] = c;
    }
    World(int w_, int h_) : w(w_), h(h_), px((size_t)w_ * h_, Rgb{236, 233, 226})
    {
        /* blocks of buildings on a grid of streets of different widths */
        int y = 0;
        while (y < h) {
            const int bh = 60 + rnd() % 90, sw = 8 + rnd() % 14;
            int x = 0;
            while (x < w) {
                const int bw = 70 + rnd() % 130, sx = 8 + rnd() % 14;
                const uint32_t kind = rnd() % 10;
                Rgb c = kind < 6 ? Rgb{225, 221, 212} : kind < 8 ? Rgb{200, 226, 190} : kind < 9 ? Rgb{176, 208, 235} : Rgb{238, 214, 200};
                rect(x, y, x + bw, y + bh, c);
                for (int k = 0; k < 4 && kind < 6; k++)   /* buildings in the block */
                    rect(x + 4 + rnd() % (bw - 20), y + 4 + rnd() % (bh - 20), x + 12 + rnd() % (bw - 14), y + 12 + rnd() % (bh - 14),
                         Rgb{(uint8_t)(212 + rnd() % 14), (uint8_t)(208 + rnd() % 14), (uint8_t)(198 + rnd() % 14)});
                rect(x + bw, y, x + bw + sx, y + bh, Rgb{255, 255, 255});   /* the street after it */
                rect(x + bw + sx / 2 - 1, y, x + bw + sx / 2 + 1, y + bh, Rgb{250, 225, 140});
                for (int k = 0; k < 2; k++)   /* labels */
                    if (rnd() % 3 == 0) {
                        const int lx = x + 6 + rnd() % (bw - 30), ly = y + 6 + rnd() % (bh - 14);
                        for (int c = 0; c < 6; c++)
                            rect(lx + c * 5, ly, lx + c * 5 + 3 + rnd() % 2, ly + 7, Rgb{70, 70, 80});
                    }
                x += bw + sx;
            }
            rect(0, y + bh, w, y + bh + sw, Rgb{255, 255, 255});
            rect(0, y + bh + sw / 2 - 1, w, y + bh + sw / 2 + 1, Rgb{250, 225, 140});
            y += bh + sw;
        }
    }
};

/* The frame as an NV12 picture's atlas: Y full size, U and V halves. */
void atlas_of(const World &wd, int ox, int oy, uint32_t w, uint32_t h, std::vector<uint8_t> *atlas, bool route)
{
    std::vector<uint8_t> y((size_t)w * h), uv((size_t)w * h / 2);
    for (uint32_t j = 0; j < h; j++)
        for (uint32_t i = 0; i < w; i++) {
            Rgb c = wd.px[(size_t)(oy + j) % wd.h * wd.w + (ox + i) % wd.w];
            const int ex = (int)i - (int)w / 2, ey = (int)j - (int)h * 3 / 4;
            if (route && std::abs(ex) < 4 && j > h / 3)   /* the route line, fixed on the frame */
                c = Rgb{40, 120, 240};
            if (route && std::abs(ex) + std::abs(ey) < 14 && ey > -10)   /* the car's arrow */
                c = Rgb{30, 30, 40};
            y[(size_t)j * w + i] = (uint8_t)(0.299 * c.r + 0.587 * c.g + 0.114 * c.b);
        }
    for (uint32_t j = 0; j < h / 2; j++)
        for (uint32_t i = 0; i < w / 2; i++) {
            const Rgb c = wd.px[(size_t)(oy + 2 * j) % wd.h * wd.w + (ox + 2 * i) % wd.w];
            uv[(size_t)j * w + 2 * i] = (uint8_t)std::lround(128 - 0.168736 * c.r - 0.331264 * c.g + 0.5 * c.b);
            uv[(size_t)j * w + 2 * i + 1] = (uint8_t)std::lround(128 + 0.5 * c.r - 0.418688 * c.g - 0.081312 * c.b);
        }
    atlas->resize((size_t)w * crk::atlas_height(h));
    crk::pack_nv12_atlas(y.data(), w, uv.data(), w, w, h, atlas->data(), 0);
}

}  // namespace

int main(int argc, char **argv)
{
    std::vector<std::pair<uint32_t, uint32_t>> sizes;
    int frames = 120, step = 4;
    for (int i = 1; i < argc; i++) {
        unsigned w, h;
        if (std::sscanf(argv[i], "%ux%u", &w, &h) == 2)
            sizes.push_back({w, h});
        else if (sizes.size() && frames == 120 && i == (int)sizes.size() + 1)
            frames = std::atoi(argv[i]);
        else
            step = std::atoi(argv[i]);
    }
    if (sizes.empty())
        sizes = {{1088, 480}, {1632, 512}};
    World world(6 * 1920, 3000);
    std::printf("synthetic street map, %d frames, the map moving %d px a frame up and %d right\n", frames, step, step / 2);
    std::printf("%-10s %9s | %-27s | %-27s | %-27s\n", "size", "full map", "direct, whole each time", "direct, changes only",
                "dictionary (index)");
    std::printf("%-10s %9s | %9s %9s %7s | %9s %9s %7s | %9s %9s %7s\n", "", "bytes", "mean", "max", "writes", "mean", "max",
                "writes", "mean", "max", "writes");
    for (const auto &sz : sizes) {
        const uint32_t w = sz.first, h = sz.second;
        double sum[3] = {}, writes[3] = {};
        size_t max[3] = {};
        size_t full = crk::block_bytes(w, h);
        std::vector<uint8_t> atlas, packed(full);
        crs::MapUpload direct(w, h), dict(w, h);
        const bool dict_ok = crs::MapUpload::supported(w, h);
        for (int f = 0; f < frames; f++) {
            atlas_of(world, 400 + f * (step / 2), 2000 - f * step, w, h, &atlas, true);
            crk::pack_blocks(atlas.data(), w, h, packed.data(), 1);
            const unsigned bank = f & 1;
            std::vector<uint8_t> a = packed, b = packed;
            const crk::UploadPlan pd = direct.plan(a, bank, false), px = dict.plan(b, bank, dict_ok);
            direct.commit(bank, true);
            dict.commit(bank, true);
            if (f < 2)
                continue;   /* the first picture of each bank goes whole */
            const size_t v[3] = {full, pd.bytes, px.bytes};
            const size_t n[3] = {1, pd.rects.size(), px.rects.size()};
            for (int k = 0; k < 3; k++) {
                sum[k] += v[k];
                writes[k] += n[k];
                max[k] = std::max(max[k], v[k]);
            }
        }
        const int n = frames - 2;
        std::printf("%-10s %9zu | %9.0f %9zu %7.1f | %9.0f %9zu %7.1f | %9.0f %9zu %7.1f\n",
                    (std::to_string(w) + "x" + std::to_string(h)).c_str(), full, sum[0] / n, max[0], writes[0] / n, sum[1] / n,
                    max[1], writes[1] / n, sum[2] / n, max[2], writes[2] / n);
    }
    return 0;
}
