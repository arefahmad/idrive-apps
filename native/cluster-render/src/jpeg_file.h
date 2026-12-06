/*
 * jpeg_file.h - a cover picture the car's media service wrote (a JPEG under its RAM disk), decoded and fitted to an
 * image layer's size, so a client shows a song's cover by naming the file instead of decoding it and sending pixels.
 */
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace cr {

/* Where cover files may come from: the media service's own folder, nothing else. */
extern const char *const kJpegDir;

/*
 * The JPEG at path, fitted to w x h RGBA (straight alpha) in *out: its centred square, the top-left `crop` of it
 * (0.25-1: 0.9 leaves out the corner Apple draws its explicit badge in), scaled by averaging, corners rounded by
 * `radius` pixels. False with *err for a path outside kJpegDir, a file over 2 MB, a picture over 2048 x 2048 or one
 * that does not decode.
 */
bool jpeg_fit(const std::string &path, uint32_t w, uint32_t h, double crop, uint32_t radius, std::vector<uint8_t> *out,
              std::string *err);

}  // namespace cr
