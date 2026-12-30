#include "jpeg_file.h"

#include <algorithm>
#include <cctype>
#include <cerrno>
#include <climits>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#define STBI_ONLY_JPEG
#define STBI_NO_STDIO
#define STBI_NO_LINEAR
#define STBI_NO_HDR
#define STBI_MAX_DIMENSIONS 2048
#define STB_IMAGE_STATIC
#define STB_IMAGE_IMPLEMENTATION
#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wsign-compare"
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wconversion"
#pragma GCC diagnostic ignored "-Wsign-conversion"
#pragma GCC diagnostic ignored "-Wcast-qual"
#pragma GCC diagnostic ignored "-Wshadow"
#pragma GCC diagnostic ignored "-Wdouble-promotion"
#pragma GCC diagnostic ignored "-Wimplicit-fallthrough"
#endif
#include "third_party/stb_image.h"
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

namespace cr {

const char *const kJpegDir = "/tmp/mediaramdisk_hu/covers/";
const char *const kSharedJpegDir = "/tmp/aref_covers/";

namespace {

const size_t kMaxFile = 2u * 1024 * 1024;

bool ends_with(const std::string &s, const char *suf)
{
    const size_t n = std::strlen(suf);
    if (s.size() < n)
        return false;
    for (size_t i = 0; i < n; i++)
        if (std::tolower((unsigned char)s[s.size() - n + i]) != suf[i])
            return false;
    return true;
}

/* Whether path is a plain .jpg name in dir: no other file on the unit can be read through this. */
bool in_dir(const std::string &path, const std::string &dir)
{
    return path.compare(0, dir.size(), dir) == 0 && path.find('/', dir.size()) == std::string::npos &&
           path.find("..") == std::string::npos && (ends_with(path, ".jpg") || ends_with(path, ".jpeg"));
}

/* The picture decoded last, RGB: a song's cover and its backdrop come from one file, one after the other. */
struct Decoded {
    dev_t dev = 0;
    ino_t ino = 0;
    off_t size = 0;
    struct timespec mtime = {0, 0}, ctime = {0, 0};
    int w = 0, h = 0;
    std::vector<uint8_t> rgb;
};
Decoded last;

bool same_file(const Decoded &d, const struct stat &st)
{
    return !d.rgb.empty() && d.dev == st.st_dev && d.ino == st.st_ino && d.size == st.st_size &&
           d.mtime.tv_sec == st.st_mtim.tv_sec && d.mtime.tv_nsec == st.st_mtim.tv_nsec &&
           d.ctime.tv_sec == st.st_ctim.tv_sec && d.ctime.tv_nsec == st.st_ctim.tv_nsec;
}

}  // namespace

bool jpeg_fit(const std::string &path, uint32_t w, uint32_t h, double crop, uint32_t radius, std::vector<uint8_t> *out,
              std::string *err)
{
    const char *dir = std::getenv("CR_JPEG_DIR") ? std::getenv("CR_JPEG_DIR") : kJpegDir;   /* tests only */
    const char *shared = std::getenv("CR_JPEG_SHARED_DIR") ? std::getenv("CR_JPEG_SHARED_DIR") : kSharedJpegDir;
    const bool ours = in_dir(path, shared);
    if (!ours && !in_dir(path, dir)) {
        *err = std::string("a cover is a .jpg file in ") + dir + " or " + shared;
        return false;
    }
    if (w == 0 || h == 0 || w > 2048 || h > 2048) {
        *err = "the layer's size is not one a cover fits";
        return false;
    }
    /* the shared folder is the apps' own, made by one of them: it must be a real folder, not a link to another */
    int dfd = AT_FDCWD;
    std::string name = path;
    if (ours) {
        const std::string sd(shared);
        dfd = ::open(sd.substr(0, sd.size() - 1).c_str(), O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
        if (dfd < 0) {
            *err = std::string("cover folder: ") + std::strerror(errno);
            return false;
        }
        name = path.substr(sd.size());
    }
    const int fd = ::openat(dfd, name.c_str(), O_RDONLY | O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC);
    const int open_errno = errno;
    if (dfd != AT_FDCWD)
        ::close(dfd);
    errno = open_errno;
    if (fd < 0) {
        *err = std::string("cover file: ") + std::strerror(errno);
        return false;
    }
    struct stat st;
    if (::fstat(fd, &st) != 0 || !S_ISREG(st.st_mode) || st.st_size <= 0 || (size_t)st.st_size > kMaxFile) {
        ::close(fd);
        *err = "cover file: not a regular file of up to 2 MB";
        return false;
    }
    if (same_file(last, st))
        ::close(fd);
    else {
    last.rgb.clear();
    std::vector<uint8_t> buf((size_t)st.st_size);
    size_t got = 0;
    while (got < buf.size()) {
        const ssize_t r = ::read(fd, buf.data() + got, buf.size() - got);
        if (r <= 0)
            break;
        got += (size_t)r;
    }
    ::close(fd);
    if (got != buf.size()) {
        *err = "cover file: short read";
        return false;
    }
    int iw = 0, ih = 0, comp = 0;
    if (!stbi_info_from_memory(buf.data(), (int)buf.size(), &iw, &ih, &comp) || iw <= 0 || ih <= 0 || iw > 2048 || ih > 2048) {
        *err = "cover file: not a JPEG of up to 2048 x 2048";
        return false;
    }
    unsigned char *px = stbi_load_from_memory(buf.data(), (int)buf.size(), &iw, &ih, &comp, 3);
    if (!px) {
        *err = std::string("cover file: ") + (stbi_failure_reason() ? stbi_failure_reason() : "does not decode");
        return false;
    }
    last.rgb.assign(px, px + (size_t)iw * ih * 3);
    stbi_image_free(px);
    last.dev = st.st_dev; last.ino = st.st_ino; last.size = st.st_size; last.mtime = st.st_mtim; last.ctime = st.st_ctim;
    last.w = iw; last.h = ih;
    }
    const int iw = last.w, ih = last.h;
    const unsigned char *px = last.rgb.data();
    /* the centred square, then its top-left `crop`; the part of that the layer's shape takes (cover fit) */
    const double side = (double)std::min(iw, ih), ox = (iw - side) / 2, oy = (ih - side) / 2;
    const double c = crop < 0.25 ? 0.25 : crop > 1 ? 1 : crop, reg = side * c;
    double rw = reg, rh = reg;
    if (w > h) rh = reg * h / w; else if (h > w) rw = reg * w / h;
    const double rx = ox + (reg - rw) / 2, ry = oy + (reg - rh) / 2, sx = rw / w, sy = rh / h;
    out->assign((size_t)w * h * 4, 0);
    for (uint32_t y = 0; y < h; y++) {
        /* each pixel the average of the source pixels under it (a box; one sample when scaling up) */
        const double fy0 = ry + y * sy, fy1 = fy0 + sy;
        int y0 = (int)fy0, y1 = (int)std::ceil(fy1);
        if (y1 <= y0) y1 = y0 + 1;
        y0 = std::max(0, std::min(ih - 1, y0)); y1 = std::max(y0 + 1, std::min(ih, y1));
        for (uint32_t x = 0; x < w; x++) {
            const double fx0 = rx + x * sx, fx1 = fx0 + sx;
            int x0 = (int)fx0, x1 = (int)std::ceil(fx1);
            if (x1 <= x0) x1 = x0 + 1;
            x0 = std::max(0, std::min(iw - 1, x0)); x1 = std::max(x0 + 1, std::min(iw, x1));
            uint32_t s[3] = {0, 0, 0}, n = 0;
            for (int yy = y0; yy < y1; yy++) {
                const unsigned char *row = px + ((size_t)yy * iw + x0) * 3;
                for (int xx = x0; xx < x1; xx++, row += 3) { s[0] += row[0]; s[1] += row[1]; s[2] += row[2]; n++; }
            }
            uint8_t *o = out->data() + ((size_t)y * w + x) * 4;
            o[0] = (uint8_t)(s[0] / n); o[1] = (uint8_t)(s[1] / n); o[2] = (uint8_t)(s[2] / n); o[3] = 255;
            if (radius) {
                const double r = std::min<double>(radius, std::min(w, h) / 2.0);
                const double cx = x + 0.5 < r ? r : x + 0.5 > w - r ? w - r : -1, cy = y + 0.5 < r ? r : y + 0.5 > h - r ? h - r : -1;
                if (cx >= 0 && cy >= 0) {
                    const double dist = std::sqrt((x + 0.5 - cx) * (x + 0.5 - cx) + (y + 0.5 - cy) * (y + 0.5 - cy));
                    const double a = r - dist + 0.5;
                    o[3] = (uint8_t)(255 * (a <= 0 ? 0 : a >= 1 ? 1 : a));
                }
            }
        }
    }
    return true;
}

void jpeg_backdrop(std::vector<uint8_t> *px, uint32_t w, uint32_t h, uint32_t blur, double dim, const uint8_t *mask)
{
    const size_t n = (size_t)w * h;
    if (!w || !h || px->size() < n * 4)
        return;
    const uint32_t r = std::min<uint32_t>(blur, std::max(w, h));
    if (r) {
        std::vector<float> a(n * 3), b(n * 3);
        for (size_t i = 0; i < n; i++)
            for (int c = 0; c < 3; c++)
                a[i * 3 + c] = (*px)[i * 4 + c];
        const float k = 1.0f / (float)(2 * r + 1);
        /* one pass along each row (horiz) or column, edges repeated */
        auto pass = [&](const std::vector<float> &src, std::vector<float> &dst, bool horiz) {
            const uint32_t lines = horiz ? h : w, len = horiz ? w : h;
            const size_t step = horiz ? 3 : (size_t)w * 3;
            const int last = (int)len - 1;
            for (uint32_t l = 0; l < lines; l++) {
                const size_t base0 = horiz ? (size_t)l * w * 3 : (size_t)l * 3;
                for (int c = 0; c < 3; c++) {
                    const size_t base = base0 + c;
                    float sum = 0;
                    for (int i = -(int)r; i <= (int)r; i++)
                        sum += src[base + (size_t)(i < 0 ? 0 : i > last ? last : i) * step];
                    for (int i = 0; i <= last; i++) {
                        dst[base + (size_t)i * step] = sum * k;
                        const int add = i + (int)r + 1, sub = i - (int)r;
                        sum += src[base + (size_t)(add > last ? last : add) * step] - src[base + (size_t)(sub < 0 ? 0 : sub) * step];
                    }
                }
            }
        };
        for (int t = 0; t < 3; t++) {
            pass(a, b, true);
            pass(b, a, false);
        }
        for (size_t i = 0; i < n; i++)
            for (int c = 0; c < 3; c++) {
                const float v = a[i * 3 + c];
                (*px)[i * 4 + c] = (uint8_t)(v < 0 ? 0 : v > 255 ? 255 : v + 0.5f);
            }
    }
    const double d = dim < 0 ? 0 : dim > 1 ? 1 : dim;
    for (size_t i = 0; i < n; i++) {
        uint8_t *o = px->data() + i * 4;
        if (d < 1)
            for (int c = 0; c < 3; c++)
                o[c] = (uint8_t)(o[c] * d + 0.5);
        if (mask)
            o[3] = mask[i];
    }
}

}  // namespace cr
