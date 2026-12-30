/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Aref Ahmad */
#include "video_window.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace crs {

bool parse_outline(const std::string &s, std::vector<float> *out, std::string *err)
{
    out->clear();
    const char *p = s.c_str();
    while (*p == ' ')
        p++;
    while (*p) {
        for (int k = 0; k < 2; k++) {
            char *end = nullptr;
            const float v = std::strtof(p, &end);
            if (end == p || !std::isfinite(v) || std::fabs(v) > 65535.0f || *end != (k ? (*end ? ' ' : 0) : ',')) {
                *err = "an outline is x,y x,y ... in pixels";
                return false;
            }
            out->push_back(v);
            p = end + (k ? 0 : 1);
        }
        while (*p == ' ')
            p++;
    }
    if (out->size() < 2 * VideoWindow::kMinPoints || out->size() > 2 * VideoWindow::kMaxPoints) {
        *err = "an outline has 3 to 32 points";
        return false;
    }
    return true;
}

namespace {

/* The distance of (x, y) from the closed outline p, inside positive (even-odd). */
float outline_distance(const std::vector<float> &p, float x, float y)
{
    float best = 1e30f;
    bool in = false;
    const size_t n = p.size() / 2;
    for (size_t i = 0, j = n - 1; i < n; j = i++) {
        const float ax = p[2 * j], ay = p[2 * j + 1], bx = p[2 * i], by = p[2 * i + 1];
        const float dx = bx - ax, dy = by - ay, len = dx * dx + dy * dy;
        const float t = len > 0 ? std::min(1.0f, std::max(0.0f, ((x - ax) * dx + (y - ay) * dy) / len)) : 0.0f;
        const float ex = x - ax - t * dx, ey = y - ay - t * dy;
        best = std::min(best, ex * ex + ey * ey);
        if ((ay > y) != (by > y) && x < ax + (y - ay) * dx / dy)
            in = !in;
    }
    return in ? std::sqrt(best) : -std::sqrt(best);
}

}  // namespace

std::vector<uint8_t> window_texture(const VideoWindow &w, const Rect &r, uint32_t *tw, uint32_t *th, float *range)
{
    /* made on the service's loop: small whatever the rect */
    *tw = std::min(256u, std::max(2u, (r.w + VideoWindow::kCell - 1) / VideoWindow::kCell));
    *th = std::min(256u, std::max(2u, (r.h + VideoWindow::kCell - 1) / VideoWindow::kCell));
    /* wide enough for the way between the outlines, so the edge moves evenly */
    float far = 0;
    for (size_t i = 0; i + 1 < w.open.size(); i += 2)
        far = std::max(far, std::fabs(outline_distance(w.closed, w.open[i], w.open[i + 1])));
    for (size_t i = 0; i + 1 < w.closed.size(); i += 2)
        far = std::max(far, std::fabs(outline_distance(w.open, w.closed[i], w.closed[i + 1])));
    *range = std::min(1024.0f, std::max(32.0f, far + 2.0f * (float)w.soft));
    std::vector<uint8_t> px((size_t)*tw * *th * 4);
    auto level = [&](float d) {
        return (uint8_t)std::lround(std::min(255.0f, std::max(1.0f, 128.0f + d * 127.0f / *range)));
    };
    for (uint32_t j = 0; j < *th; j++)
        for (uint32_t i = 0; i < *tw; i++) {
            const float x = (float)r.x + ((float)i + 0.5f) * (float)r.w / (float)*tw;
            const float y = (float)r.y + ((float)j + 0.5f) * (float)r.h / (float)*th;
            uint8_t *q = &px[((size_t)j * *tw + i) * 4];
            q[0] = level(outline_distance(w.closed, x, y));
            q[1] = level(outline_distance(w.open, x, y));
            q[2] = 0;
            q[3] = 255;
        }
    return px;
}

float window_ease(float u, bool opening)
{
    u = std::min(1.0f, std::max(0.0f, u));
    /* 0 to 1 with no speed and no jerk at either end */
    auto s = [](float t) { return t * t * t * (t * (t * 6.0f - 15.0f) + 10.0f); };
    /* opening gets going sooner than it settles; closing leaves softly */
    return opening ? 1.0f - std::pow(1.0f - s(u), 1.6f) : 1.0f - std::pow(s(1.0f - u), 1.25f);
}

float WindowMove::at(int64_t now_ms) const
{
    if (!ms || now_ms >= start_ms + (int64_t)ms)
        return to;
    const float u = now_ms <= start_ms ? 0.0f : (float)(now_ms - start_ms) / (float)ms;
    return from + (to - from) * window_ease(u, to > from);
}

Animation WindowMove::keys(int64_t now_ms) const
{
    Animation a;
    a.property = Animated::Uniform;
    a.uniform = "u_open";
    a.width = 1;
    const int64_t begin = std::max(now_ms, start_ms), end = start_ms + (int64_t)ms;
    const uint32_t left = end > begin ? (uint32_t)(end - begin) : 0;
    /* a key every 60th of a second or so: linear between them */
    const uint32_t n = std::max(1u, std::min(255u, (left + 15) / 16));
    uint32_t last = 0;
    for (uint32_t i = 0; i <= n; i++) {
        const uint32_t t = left * i / n;
        if (i && t == last)
            continue;
        a.t.push_back(t);
        a.v.push_back(i == n ? to : at(begin + t));
        last = t;
    }
    if (a.t.size() == 1) {   /* nothing left of it: there at once */
        a.t.push_back(1);
        a.v[0] = to;
        a.v.push_back(to);
    }
    return a;
}

std::string window_shader(const std::string &picture)
{
    std::string s = picture;
    auto all = [&](const std::string &from, const std::string &to) {
        for (size_t at = 0; (at = s.find(from, at)) != std::string::npos; at += to.size())
            s.replace(at, from.size(), to);
    };
    all("v_uv", "w_uv");
    all("varying vec2 w_uv;", "varying vec2 v_uv;\n"
                              "uniform sampler2D u_window;\n"
                              "uniform vec4 u_from;\n"
                              "uniform vec2 u_soft;\n"
                              "uniform float u_open;\n"
                              "vec2 w_uv;");
    all("void main()", "void picture()");
    /* the picture's place runs from u_from (in the quad's own 0..1) to the
     * whole quad; the outline between the two, and its edge u_soft.x wide */
    return s + "\nvoid main() {\n"
               "    vec2 size = mix(u_from.zw, vec2(1.0), u_open);\n"
               "    w_uv = clamp((v_uv - mix(u_from.xy, vec2(0.0), u_open)) / size, 0.0, 1.0);\n"
               "    picture();\n"
               "    vec2 d = (texture2D(u_window, v_uv).rg * 255.0 - 128.0) * u_soft.y;\n"
               "    gl_FragColor.a *= smoothstep(-u_soft.x, u_soft.x, mix(d.x, d.y, u_open));\n"
               "}";
}

}  // namespace crs
