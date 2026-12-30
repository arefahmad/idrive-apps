/*
 * jpeg_file.h - a cover picture the car's media service wrote (a JPEG under its RAM disk), decoded and fitted to an
 * image layer's size, so a client shows a song's cover by naming the file instead of decoding it and sending pixels.
 */
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace cr {

/* Where cover files may come from: the media service's own folder, and the one the apps share covers in (a song's
 * cover kept from before, there before the car writes its file). Nothing else. */
extern const char *const kJpegDir;
extern const char *const kSharedJpegDir;

/*
 * The JPEG at path, fitted to w x h RGBA (straight alpha) in *out: its centred square, the top-left `crop` of it
 * (0.25-1: 0.9 leaves out the corner Apple draws its explicit badge in), scaled by averaging, corners rounded by
 * `radius` pixels. False with *err for a path outside those two folders, a file over 2 MB, a picture over 2048 x 2048 or one
 * that does not decode.
 */
bool jpeg_fit(const std::string &path, uint32_t w, uint32_t h, double crop, uint32_t radius, std::vector<uint8_t> *out,
              std::string *err);

/*
 * A backdrop made from the fitted picture in place (w x h RGBA): softened by a box blur of `blur` pixels (three passes
 * each way, close to a gaussian; 0: none), its colours times `dim` (0-1), and its alpha the mask's (w x h, one byte a
 * pixel; nullptr: kept). What a client did per song in JavaScript (decode, blur, mask, send ~360 KB), done here in a
 * few ms so the backdrop shows with its cover.
 */
void jpeg_backdrop(std::vector<uint8_t> *px, uint32_t w, uint32_t h, uint32_t blur, double dim, const uint8_t *mask);

}  // namespace cr
