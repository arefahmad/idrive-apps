/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Aref Ahmad */
/* A host's window (PROTOCOL.md "The host's window"): the hosted picture seen
 * through a soft-edged shape that opens and closes by itself on the display,
 * the picture growing with it. */
#ifndef CRS_VIDEO_WINDOW_H
#define CRS_VIDEO_WINDOW_H

#include <cstdint>
#include <string>
#include <vector>

#include "graph.h"

namespace crs {

struct VideoWindow {
    static const size_t kMinPoints = 3, kMaxPoints = 32;
    static const uint32_t kMaxSoft = 64, kMaxMs = 5000;
    static const uint32_t kCell = 8;   /* a texel of the shapes' texture, in pixels */

    /* The outlines closed and open, x, y pairs in the target's pixels: at
     * least kMinPoints points each; both empty: no window. */
    std::vector<float> closed, open;
    /* The host's rect, and where the whole of the picture that fills it is
     * drawn while the window is closed. */
    Rect rect, from;
    uint32_t soft = 0;     /* the edge's softness, either side of the outline */
    bool is_open = false;
    uint32_t ms = 0;       /* how long opening or closing all the way takes; 0: at once */

    bool on() const { return !closed.empty(); }
    /* The same shapes and places: only is_open and ms may differ. */
    bool same_shape(const VideoWindow &o) const
    {
        return closed == o.closed && open == o.open && soft == o.soft && rect == o.rect && from == o.from;
    }
};

/* "x,y x,y ..." into pairs; false with *err. */
bool parse_outline(const std::string &s, std::vector<float> *out, std::string *err);

/* The distances (pixels, inside positive) of each texel's centre of a texture
 * over r from both outlines, in the red and green channels: 128 is on the
 * outline, *range pixels are 127 levels. Blue 0, alpha 255. */
std::vector<uint8_t> window_texture(const VideoWindow &w, const Rect &r, uint32_t *tw, uint32_t *th, float *range);

/* How far open it is, u (0..1) of the way through opening, or closing. */
float window_ease(float u, bool opening);

/* From how far open it is now to where w says, as linear keys. */
struct WindowMove {
    float from = 0, to = 0;   /* 0 closed, 1 open */
    int64_t start_ms = 0;
    uint32_t ms = 0;
    float at(int64_t now_ms) const;
    /* the shutter of the motion blur: how far the picture and the edge move
     * in this long is what they are smeared over (u_open.y lags .x by it) */
    static const int64_t kShutterMs = 40;
    bool moving(int64_t now_ms) const { return ms && now_ms < start_ms + (int64_t)ms + kShutterMs; }
    Animation keys(int64_t now_ms) const;
};

/* A video's fragment shader (the atlas's or the packed blocks') drawing
 * through a window. */
std::string window_shader(const std::string &picture);

}  // namespace crs

#endif
