#pragma once
// Pair kerning from an OpenType GPOS table (phase 2.2b): the lookups of the 'kern' feature, pair adjustment in both
// formats (glyph pairs and class pairs), also when wrapped in extension lookups. stb_truetype 1.26 reads only
// unwrapped pair lookups, and Source Sans 3 keeps all its kerning in extension lookups: without this the interface's
// font had no kerning at all. Every read is checked against the size of the font file.

#include <cstddef>
#include <cstdint>
#include <vector>

namespace aeternum::render {

class GposKerning {
public:
    // `font` is the whole file, `gpos` the offset of its GPOS table (0: none). False if there is no kerning to read.
    bool load(const std::uint8_t* font, std::size_t size, std::uint32_t gpos);
    [[nodiscard]] bool empty() const { return subtables_.empty(); }
    // The x advance adjustment of the pair, in font units (0 if the font says nothing about it).
    [[nodiscard]] int advance(std::uint16_t left, std::uint16_t right) const;

private:
    struct Subtable {
        std::uint32_t offset;  // of the PairPos subtable
        int lookup;            // index of its lookup: the first subtable of a lookup that has the pair decides
    };
    [[nodiscard]] std::uint16_t u16(std::size_t at) const;
    [[nodiscard]] std::uint32_t u32(std::size_t at) const;
    [[nodiscard]] int coverage(std::size_t table, std::uint16_t glyph) const;     // index, or -1
    [[nodiscard]] int class_of(std::size_t table, std::uint16_t glyph) const;      // class, 0 if not listed
    [[nodiscard]] bool pair(const Subtable& s, std::uint16_t left, std::uint16_t right, int& value) const;

    const std::uint8_t* data_ = nullptr;
    std::size_t size_ = 0;
    std::vector<Subtable> subtables_;
};

}  // namespace aeternum::render
