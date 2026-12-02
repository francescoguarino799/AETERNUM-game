#include "render/kerning.hpp"

#include <algorithm>
#include <bit>

namespace aeternum::render {

namespace {

// Bytes of a ValueRecord with this format: two per field present (placements, advances, device offsets).
std::size_t value_size(std::uint16_t format) { return 2u * static_cast<std::size_t>(std::popcount(static_cast<unsigned>(format & 0xFFu))); }

}  // namespace

std::uint16_t GposKerning::u16(std::size_t at) const {
    if (data_ == nullptr || at + 2 > size_) return 0;
    return static_cast<std::uint16_t>((data_[at] << 8) | data_[at + 1]);
}

std::uint32_t GposKerning::u32(std::size_t at) const { return (static_cast<std::uint32_t>(u16(at)) << 16) | u16(at + 2); }

bool GposKerning::load(const std::uint8_t* font, std::size_t size, std::uint32_t gpos) {
    data_ = font;
    size_ = size;
    subtables_.clear();
    if (font == nullptr || gpos == 0 || static_cast<std::size_t>(gpos) + 10 > size) return false;
    const std::size_t features = gpos + u16(gpos + 6u), lookups = gpos + u16(gpos + 8u);
    // The lookups of the 'kern' feature, of every script and language.
    std::vector<int> kern;
    const int feature_count = u16(features);
    for (int i = 0; i < feature_count; ++i) {
        const std::size_t record = features + 2 + static_cast<std::size_t>(i) * 6;
        if (record + 6 > size || font[record] != 'k' || font[record + 1] != 'e' || font[record + 2] != 'r' || font[record + 3] != 'n') continue;
        const std::size_t feature = features + u16(record + 4);
        const int count = u16(feature + 2);
        for (int k = 0; k < count; ++k) kern.push_back(u16(feature + 4 + static_cast<std::size_t>(k) * 2));
    }
    std::sort(kern.begin(), kern.end());
    kern.erase(std::unique(kern.begin(), kern.end()), kern.end());
    const int lookup_count = u16(lookups);
    for (const int index : kern) {
        if (index >= lookup_count) continue;
        const std::size_t lookup = lookups + u16(lookups + 2 + static_cast<std::size_t>(index) * 2);
        const int type = u16(lookup), count = u16(lookup + 4);
        for (int s = 0; s < count; ++s) {
            std::size_t sub = lookup + u16(lookup + 6 + static_cast<std::size_t>(s) * 2);
            int t = type;
            if (t == 9) {  // extension: the real lookup type and a 32-bit offset
                if (u16(sub) != 1) continue;
                t = u16(sub + 2);
                sub += u32(sub + 4);
            }
            const int format = u16(sub);
            if (t == 2 && (format == 1 || format == 2) && sub < size) subtables_.push_back(Subtable{static_cast<std::uint32_t>(sub), index});
        }
    }
    return !subtables_.empty();
}

int GposKerning::coverage(std::size_t table, std::uint16_t glyph) const {
    const int format = u16(table), count = u16(table + 2);
    int lo = 0, hi = count - 1;
    while (lo <= hi) {
        const int mid = (lo + hi) / 2;
        if (format == 1) {
            const std::uint16_t g = u16(table + 4 + static_cast<std::size_t>(mid) * 2);
            if (g == glyph) return mid;
            if (g < glyph) lo = mid + 1;
            else hi = mid - 1;
        } else if (format == 2) {
            const std::size_t r = table + 4 + static_cast<std::size_t>(mid) * 6;
            const std::uint16_t start = u16(r), end = u16(r + 2);
            if (glyph < start) hi = mid - 1;
            else if (glyph > end) lo = mid + 1;
            else return u16(r + 4) + (glyph - start);
        } else {
            return -1;
        }
    }
    return -1;
}

int GposKerning::class_of(std::size_t table, std::uint16_t glyph) const {
    const int format = u16(table);
    if (format == 1) {
        const std::uint16_t start = u16(table + 2), count = u16(table + 4);
        if (glyph >= start && glyph < start + count) return u16(table + 6 + static_cast<std::size_t>(glyph - start) * 2);
        return 0;
    }
    if (format != 2) return 0;
    int lo = 0, hi = u16(table + 2) - 1;
    while (lo <= hi) {
        const int mid = (lo + hi) / 2;
        const std::size_t r = table + 4 + static_cast<std::size_t>(mid) * 6;
        if (glyph < u16(r)) hi = mid - 1;
        else if (glyph > u16(r + 2)) lo = mid + 1;
        else return u16(r + 4);
    }
    return 0;
}

bool GposKerning::pair(const Subtable& s, std::uint16_t left, std::uint16_t right, int& value) const {
    const std::size_t st = s.offset;
    const int format = u16(st);
    const std::uint16_t vf1 = u16(st + 4), vf2 = u16(st + 6);
    const int index = coverage(st + u16(st + 2), left);
    if (index < 0) return false;
    const auto x_advance = [&](std::size_t record) {
        if ((vf1 & 0x0004u) == 0) return 0;
        return static_cast<int>(static_cast<std::int16_t>(u16(record + value_size(vf1 & 0x0003u))));
    };
    if (format == 1) {
        if (index >= u16(st + 8)) return false;
        const std::size_t set = st + u16(st + 10 + static_cast<std::size_t>(index) * 2);
        const std::size_t record_size = 2 + value_size(vf1) + value_size(vf2);
        int lo = 0, hi = u16(set) - 1;
        while (lo <= hi) {
            const int mid = (lo + hi) / 2;
            const std::size_t r = set + 2 + static_cast<std::size_t>(mid) * record_size;
            const std::uint16_t second = u16(r);
            if (second == right) {
                value = x_advance(r + 2);
                return true;
            }
            if (second < right) lo = mid + 1;
            else hi = mid - 1;
        }
        return false;
    }
    const int c1 = class_of(st + u16(st + 8), left), c2 = class_of(st + u16(st + 10), right);
    const int c1_count = u16(st + 12), c2_count = u16(st + 14);
    if (c1 >= c1_count || c2 >= c2_count) return false;
    const std::size_t record = st + 16 + (static_cast<std::size_t>(c1) * static_cast<std::size_t>(c2_count) + static_cast<std::size_t>(c2)) * (value_size(vf1) + value_size(vf2));
    value = x_advance(record);
    return true;
}

int GposKerning::advance(std::uint16_t left, std::uint16_t right) const {
    int total = 0, applied = -1;
    for (const Subtable& s : subtables_) {
        if (s.lookup == applied) continue;  // the first subtable of a lookup that has the pair decides for it
        int v = 0;
        if (pair(s, left, right, v)) {
            total += v;
            applied = s.lookup;
        }
    }
    return total;
}

}  // namespace aeternum::render
