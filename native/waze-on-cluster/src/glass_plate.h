// SPDX-License-Identifier: GPL-3.0-or-later
/* A glass plate over a hosted map, as Apple Maps' own direction card: the map
 * shows through it blurred. A host whose layout is named <owner>/glass asks
 * for one: its place for the turn card (cr::Host card_x, card_top,
 * card_bottom, card_w, in the host's target) is the plate's, top and bottom
 * both set. The host's own layers draw what stands on it; the turn card is
 * not drawn there.
 *
 * The cluster blurs nothing: each picture that goes to the map's layer also
 * gives a tiny picture of the part under the plate (kGlassW x kGlassH, about
 * 4 KB), averaged and blurred here, which an effect layer stretches smoothly
 * over the plate's shape with a little grey, a little light and a rim. The
 * numbers are from a photo of Apple's card on a BMW cluster (2026-12-30): the
 * map's own brightness (x 1.06, 1.02, 0.96), a 14 px line spread over 50-94
 * px, a rim 1.5 px wide, brightest along the top and the bottom. */
#ifndef WOC_GLASS_PLATE_H
#define WOC_GLASS_PLATE_H

#include <stdint.h>
#include <string>
#include <vector>

namespace woc {

const unsigned kGlassW = 72, kGlassH = 16;
const int kGlassPad = 24;      /* px of map round the plate that blur into it */

/* The layout's name asks for a plate. */
bool glass_layout(const std::string &layout);
/* The part of a w x h picture (a 4:2:0 atlas, yuv_atlas.h) under a plate of
 * pw x ph at px,py of it, as kGlassW x kGlassH RGBA. Outside the picture its
 * edge goes on. False when the sizes do not fit. */
bool glass_picture(const std::vector<uint8_t> &atlas, unsigned w, unsigned h, int px, int py, unsigned pw,
                   unsigned ph, std::vector<uint8_t> *rgba);
/* The map's bottom edge under the gauges' gap, as kGlassW x kGlassH RGBA, for an app that draws a plate of its own
 * below the unhosted map (main.cpp: /dev/shm/waze-map-glass.rgba): x from kStripX0 to kStripX1 of the picture's
 * width, its last 1 - kStripY0 rows, blurred the same way. */
const double kStripX0 = 0.30, kStripX1 = 0.70, kStripY0 = 0.94;
bool glass_strip(const std::vector<uint8_t> &atlas, unsigned w, unsigned h, std::vector<uint8_t> *rgba);
/* The plate's fragment shader for its size (GLSL ES 1.00; the sampler u_map). */
std::string glass_shader(unsigned pw, unsigned ph);

}  // namespace woc

#endif
