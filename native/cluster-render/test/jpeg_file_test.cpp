/* jpeg_file_test - jpeg_fit: real covers fitted, the folder rule, sizes, timing. Covers from CR_JPEG_TEST_DIR (optional). */
#include "../src/jpeg_file.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <dirent.h>
#include <string>
#include <sys/stat.h>
#include <unistd.h>

static int fails = 0, oks = 0;
#define CHECK(c, m) do { if (c) { oks++; std::printf("ok   %s\n", m); } else { fails++; std::printf("FAIL %s\n", m); } } while (0)

int main()
{
    const char *src = std::getenv("CR_JPEG_TEST_DIR");
    char tmpl[] = "/tmp/jpegtestXXXXXX";
    const std::string dir = std::string(mkdtemp(tmpl)) + "/";
    setenv("CR_JPEG_DIR", dir.c_str(), 1);
    std::vector<uint8_t> out;
    std::string err;
    CHECK(!cr::jpeg_fit("/etc/passwd", 10, 10, 1, 0, &out, &err), "a path outside the folder is refused");
    CHECK(!cr::jpeg_fit(dir + "../x.jpg", 10, 10, 1, 0, &out, &err), "a path with .. is refused");
    CHECK(!cr::jpeg_fit(dir + "sub/x.jpg", 10, 10, 1, 0, &out, &err), "a path in a sub-folder is refused");
    CHECK(!cr::jpeg_fit(dir + "x.png", 10, 10, 1, 0, &out, &err), "a name not ending .jpg is refused");
    FILE *f = std::fopen((dir + "bad.jpg").c_str(), "wb"); std::fputs("not a jpeg", f); std::fclose(f);
    CHECK(!cr::jpeg_fit(dir + "bad.jpg", 10, 10, 1, 0, &out, &err), "a file that isn't a JPEG is refused");
    CHECK(symlink("/etc/passwd", (dir + "link.jpg").c_str()) == 0, "a symlink made");
    CHECK(!cr::jpeg_fit(dir + "link.jpg", 10, 10, 1, 0, &out, &err), "a symlink is refused");
    /* the shared folder: a cover of ours, decoded once for cover and backdrop, again once rewritten; never through a link */
    char tmpl2[] = "/tmp/jpegsharedXXXXXX";
    const std::string sdir = std::string(mkdtemp(tmpl2)) + "/";
    setenv("CR_JPEG_SHARED_DIR", sdir.c_str(), 1);
    if (src) {
        std::vector<uint8_t> one, two, three;
        CHECK(std::system(("ls '" + std::string(src) + "'/*.jpg | head -1 | xargs -I{} cp {} '" + sdir + "a.jpg'").c_str()) == 0, "a shared cover");
        CHECK(cr::jpeg_fit(sdir + "a.jpg", 170, 170, 1, 3, &one, &err) && cr::jpeg_fit(sdir + "a.jpg", 170, 170, 1, 3, &two, &err) && one == two,
              "a shared cover is taken, the same the second time");
        CHECK(std::system(("ls '" + std::string(src) + "'/*.jpg | sed -n 2p | xargs -I{} cp {} '" + sdir + "b.jpg' && mv '" + sdir + "b.jpg' '" + sdir + "a.jpg'").c_str()) == 0 &&
              cr::jpeg_fit(sdir + "a.jpg", 170, 170, 1, 3, &three, &err) && three != one, "replaced by another picture: the new one");
        const std::string ln = sdir.substr(0, sdir.size() - 1) + "ln";
        CHECK(symlink(sdir.c_str(), ln.c_str()) == 0, "a link to the folder made");
        setenv("CR_JPEG_SHARED_DIR", (ln + "/").c_str(), 1);
        CHECK(!cr::jpeg_fit(ln + "/a.jpg", 10, 10, 1, 0, &out, &err), "a shared folder that is a link is refused");
        unlink(ln.c_str());
        setenv("CR_JPEG_SHARED_DIR", sdir.c_str(), 1);
    }
    CHECK(!cr::jpeg_fit(sdir + "../passwd.jpg", 10, 10, 1, 0, &out, &err), "a path out of the shared folder is refused");
    if (src) {
        DIR *d = opendir(src);
        int n = 0;
        double ms = 0;
        while (struct dirent *e = d ? readdir(d) : nullptr) {
            std::string name = e->d_name;
            if (name.size() < 5 || name.substr(name.size() - 4) != ".jpg" || n >= 20) continue;
            const std::string to = dir + "c" + std::to_string(n) + ".jpg";
            std::string cmd = "cp '" + std::string(src) + "/" + name + "' '" + to + "'";
            if (std::system(cmd.c_str()) != 0) continue;
            auto t0 = std::chrono::steady_clock::now();
            const bool ok = cr::jpeg_fit(to, 300, 300, 0.9, 18, &out, &err);
            ms += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
            if (!ok) { std::printf("FAIL %s: %s\n", name.c_str(), err.c_str()); fails++; continue; }
            n++;
            if (n == 1) {
                CHECK(out.size() == 300 * 300 * 4, "300 x 300 RGBA out");
                CHECK(out[3] == 0 && out[(150 * 300 + 150) * 4 + 3] == 255, "corners rounded, the middle opaque");
                FILE *o = std::fopen("/tmp/jpeg_fit_sample.rgba", "wb"); std::fwrite(out.data(), 1, out.size(), o); std::fclose(o);
                CHECK(std::system(("cp '" + to + "' /tmp/jpeg_fit_sample.jpg").c_str()) == 0, "the sample's JPEG copied beside it");
            }
        }
        if (d) closedir(d);
        std::printf("ok   %d covers fitted to 300 x 300, %.1f ms each on average\n", n, n ? ms / n : 0);
    }
    {
        /* jpeg_backdrop: a flat picture stays flat when blurred, dims, and takes the mask's alpha */
        std::vector<uint8_t> px(40 * 30 * 4), mask(40 * 30);
        for (size_t i = 0; i < 40 * 30; i++) { px[i * 4] = 200; px[i * 4 + 1] = 100; px[i * 4 + 2] = 50; px[i * 4 + 3] = 255; mask[i] = (uint8_t)(i % 251); }
        cr::jpeg_backdrop(&px, 40, 30, 6, 0.6, mask.data());
        bool flat = true, alpha = true;
        for (size_t i = 0; i < 40 * 30; i++) {
            if (px[i * 4] != 120 || px[i * 4 + 1] != 60 || px[i * 4 + 2] != 30) flat = false;
            if (px[i * 4 + 3] != mask[i]) alpha = false;
        }
        CHECK(flat, "a flat picture blurred and dimmed by 0.6");
        CHECK(alpha, "the backdrop's alpha is the mask's");
        /* a hard edge softens: the pixel beside it is between the two sides */
        std::vector<uint8_t> e(20 * 20 * 4, 255);
        for (int y = 0; y < 20; y++) for (int x = 0; x < 10; x++) for (int c = 0; c < 3; c++) e[(y * 20 + x) * 4 + c] = 0;
        cr::jpeg_backdrop(&e, 20, 20, 3, 1, nullptr);
        CHECK(e[(10 * 20 + 9) * 4] > 40 && e[(10 * 20 + 9) * 4] < 215 && e[(10 * 20 + 0) * 4] < 10, "an edge blurred, the far side kept");
        CHECK(e[(10 * 20 + 9) * 4 + 3] == 255, "no mask: the alpha kept");
        if (src) {
            std::vector<uint8_t> m(300 * 300, 200), o2;
            const std::string to = dir + "c0.jpg";
            auto t0 = std::chrono::steady_clock::now();
            if (cr::jpeg_fit(to, 300, 300, 1, 0, &o2, &err)) {
                cr::jpeg_backdrop(&o2, 300, 300, 24, 0.6, m.data());
                std::printf("ok   a 300 x 300 backdrop (fit, blur 24, dim, mask) in %.1f ms\n",
                            std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count());
                FILE *o = std::fopen("/tmp/jpeg_backdrop_sample.rgba", "wb"); std::fwrite(o2.data(), 1, o2.size(), o); std::fclose(o);
            }
        }
    }
    std::printf("%d ok, %d failed\n", oks, fails);
    return fails ? 1 : 0;
}
