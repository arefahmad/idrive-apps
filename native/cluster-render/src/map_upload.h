/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Robert Nisipeanu */
#ifndef CRS_MAP_UPLOAD_H
#define CRS_MAP_UPLOAD_H

#include "block_pack.h"
#include "dirty_tiles.h"

namespace crs {

/* Split only the exact planner's writes. Hidden tiles and the noise
 * filter's decisions belong to that planner. */
void trim_map(crk::UploadPlan *plan, const uint8_t *shown, const uint8_t *frame, uint32_t w, uint32_t h);

class MapUpload {
public:
    using Bytes = std::vector<uint8_t>;
    /* An indexed bank has the same physical size and sampling as a direct
     * bank. Its first rows address the following rows in 8-byte units: for
     * the 1088x480 map (the constants below) the first 30 of 120, for a
     * w x h picture (any size supported() takes) the first ceil(h / 16) of
     * h / 4, each row w / 2 texels of 4 bytes. */
    static constexpr size_t kTable = 65536;
    static constexpr size_t kRow = 544 * 4;
    static constexpr size_t kIndices = 30 * kRow;
    static constexpr size_t kBytes = 120 * kRow;

    /* The banks and the dictionary of a w x h map, the 1088x480 one by
     * default. */
    explicit MapUpload(uint32_t w = 1088, uint32_t h = 480);
    /* Whether w x h (a packed map, multiples of 4) has banks: its blocks
     * fit a dictionary's 16-bit index (crk::map_index_fits). */
    static bool supported(uint32_t w, uint32_t h);
    /* What a layer's banks and dictionary take: two banks, the dictionary
     * being built and the lookup table. */
    static size_t memory(uint32_t w, uint32_t h);
    /* This map's bank, its texel row and the index table in bytes. */
    size_t bytes() const { return bytes_; }
    size_t row() const { return row_; }
    size_t indices() const { return indices_; }

    crk::UploadPlan plan(Bytes &blocks, unsigned bank, bool index);
    void commit(unsigned bank, bool ok);
    bool indexed(unsigned bank) const { return banks_[bank].indexed; }
    void reset();
    const Bytes &pixels(unsigned bank) const { return banks_[bank].bytes; }

private:
    struct Bank {
        Bytes bytes;
        bool indexed = false;
    };
    uint32_t blocks_w_, texels_w_;
    size_t row_, indices_, bytes_;
    Bank banks_[2];
    Bytes dictionary_;
    std::vector<uint16_t> lookup_;
    size_t encode(const Bytes &blocks, size_t limit);
};

}  // namespace crs
#endif
