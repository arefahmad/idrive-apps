// SPDX-License-Identifier: GPL-3.0-or-later
#include "glass_plate.h"

#include <algorithm>
#include <cstdio>

namespace woc {

bool glass_layout(const std::string &layout)
{
    static const std::string end = "/glass";
    return layout.size() > end.size() && layout.compare(layout.size() - end.size(), end.size(), end) == 0;
}

/* [1 4 6 4 1] / 16 along one axis, its edge going on */
static void blur(std::vector<int> *v, bool across)
{
    const std::vector<int> a = *v;
    const int w = (int)kGlassW, h = (int)kGlassH;
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++)
            for (int c = 0; c < 3; c++) {
                const auto at = [&](int d) {
                    const int xx = across ? std::max(0, std::min(w - 1, x + d)) : x;
                    const int yy = across ? y : std::max(0, std::min(h - 1, y + d));
                    return a[(size_t)(yy * w + xx) * 3 + c];
                };
                (*v)[(size_t)(y * w + x) * 3 + c] = (at(-2) + at(2) + 4 * (at(-1) + at(1)) + 6 * at(0) + 8) / 16;
            }
}

/* The rw x rh part at x0,y0 of a picture, averaged to kGlassW x kGlassH and blurred */
static bool shrink(const std::vector<uint8_t> &atlas, unsigned w, unsigned h, int x0, int y0, int rw, int rh,
                   std::vector<uint8_t> *rgba)
{
    if (!w || !h || w % 2 || h % 2 || rw < 2 || rh < 2 || atlas.size() != (size_t)w * (h + h / 2))
        return false;
    const uint8_t *Y = atlas.data(), *U = Y + (size_t)w * h, *V = U + w / 2;
    std::vector<int> v((size_t)kGlassW * kGlassH * 3);
    for (int gy = 0; gy < (int)kGlassH; gy++) {
        const int ya = y0 + gy * rh / (int)kGlassH, yb = std::max(ya + 1, y0 + (gy + 1) * rh / (int)kGlassH);
        for (int gx = 0; gx < (int)kGlassW; gx++) {
            const int xa = x0 + gx * rw / (int)kGlassW, xb = std::max(xa + 1, x0 + (gx + 1) * rw / (int)kGlassW);
            int sy = 0, su = 0, sv = 0, n = 0, m = 0;
            for (int y = ya; y < yb; y++) {
                const int yy = std::max(0, std::min((int)h - 1, y));
                for (int x = xa; x < xb; x++, n++)
                    sy += Y[(size_t)yy * w + std::max(0, std::min((int)w - 1, x))];
                if ((y - ya) % 2)
                    continue;
                for (int x = xa; x < xb; x += 2, m++) {
                    const size_t o = (size_t)(yy / 2) * w + (size_t)std::max(0, std::min((int)w - 1, x)) / 2;
                    su += U[o];
                    sv += V[o];
                }
            }
            /* full-range BT.601, as the map's own shader */
            const float l = sy / (float)n, u = su / (float)m - 128.f, k = sv / (float)m - 128.f;
            const float rgb[3] = {l + 1.402f * k, l - 0.344136f * u - 0.714136f * k, l + 1.772f * u};
            for (int c = 0; c < 3; c++)
                v[(size_t)(gy * (int)kGlassW + gx) * 3 + c] = (int)(std::max(0.f, std::min(255.f, rgb[c])) * 16 + .5f);
        }
    }
    for (int k = 0; k < 4; k++) {
        blur(&v, true);
        if (k < 3)
            blur(&v, false);
    }
    rgba->resize((size_t)kGlassW * kGlassH * 4);
    for (size_t i = 0; i < (size_t)kGlassW * kGlassH; i++) {
        for (int c = 0; c < 3; c++)
            (*rgba)[i * 4 + c] = (uint8_t)std::min(255, (v[i * 3 + c] + 8) / 16);
        (*rgba)[i * 4 + 3] = 255;
    }
    return true;
}

bool glass_picture(const std::vector<uint8_t> &atlas, unsigned w, unsigned h, int px, int py, unsigned pw,
                   unsigned ph, std::vector<uint8_t> *rgba)
{
    return pw && ph && shrink(atlas, w, h, px - kGlassPad, py - kGlassPad, (int)pw + 2 * kGlassPad,
                              (int)ph + 2 * kGlassPad, rgba);
}

bool glass_strip(const std::vector<uint8_t> &atlas, unsigned w, unsigned h, std::vector<uint8_t> *rgba)
{
    const int x0 = (int)(w * kStripX0), y0 = (int)(h * kStripY0);
    return shrink(atlas, w, h, x0, y0, (int)(w * kStripX1) - x0, (int)h - y0, rgba);
}

std::string glass_shader(unsigned pw, unsigned ph)
{
    char s[1900];
    const float w = (float)pw, h = (float)ph, r = std::min(28.f, h / 2);
    std::snprintf(s, sizeof s,
                  "#version 100\n"
                  "precision mediump float;\n"
                  "varying vec2 v_uv;\n"
                  "uniform sampler2D u_map;\n"
                  "const vec2 S = vec2(%.1f, %.1f);\n"
                  "const vec2 A = vec2(%.6f, %.6f), B = vec2(%.6f, %.6f);\n"
                  "void main() {\n"
                  "    vec2 p = (v_uv - 0.5) * S, q = abs(p) - (S * 0.5 - %.1f);\n"
                  "    float d = length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - %.1f;\n"
                  "    vec3 c = texture2D(u_map, A + v_uv * B).rgb;\n"
                  "    c = mix(c, vec3(dot(c, vec3(0.3333))), 0.14) * 0.95 + 0.035;\n"
                  "    float e = (d + 1.0) * 1.05, y = abs(p.y) / (S.y * 0.5); y *= y; y *= y * y;\n"
                  "    c += 0.18 * exp(-e * e) * (0.3 + 0.7 * y);\n"
                  "    gl_FragColor = vec4(c, clamp(0.5 - d, 0.0, 1.0));\n"
                  "}\n",
                  w, h, kGlassPad / (w + 2 * kGlassPad), kGlassPad / (h + 2 * kGlassPad), w / (w + 2 * kGlassPad),
                  h / (h + 2 * kGlassPad), r, r);
    return s;
}

}  // namespace woc
