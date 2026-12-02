#include "geodata/grib.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace aeternum::geodata {

namespace {

std::uint32_t be16(const std::uint8_t* p) { return static_cast<std::uint32_t>((p[0] << 8) | p[1]); }
std::uint32_t be24(const std::uint8_t* p) { return (static_cast<std::uint32_t>(p[0]) << 16) | (static_cast<std::uint32_t>(p[1]) << 8) | p[2]; }
std::uint32_t be32(const std::uint8_t* p) { return (static_cast<std::uint32_t>(p[0]) << 24) | be24(p + 1); }
std::uint64_t be64(const std::uint8_t* p) { return (static_cast<std::uint64_t>(be32(p)) << 32) | be32(p + 4); }
// Sign in the top bit (GRIB "sign and magnitude" integers).
int sm16(const std::uint8_t* p) { const auto v = be16(p); return (v & 0x8000u) ? -static_cast<int>(v & 0x7FFFu) : static_cast<int>(v); }
int sm24(const std::uint8_t* p) { const auto v = be24(p); return (v & 0x800000u) ? -static_cast<int>(v & 0x7FFFFFu) : static_cast<int>(v); }
int sm32(const std::uint8_t* p) { const auto v = be32(p); return (v & 0x80000000u) ? -static_cast<int>(v & 0x7FFFFFFFu) : static_cast<int>(v); }

// IBM 32-bit float of GRIB 1.
double ibm32(const std::uint8_t* p) {
    const bool negative = (p[0] & 0x80) != 0;
    const int exponent = p[0] & 0x7F;
    const double mantissa = static_cast<double>(be24(p + 1));
    const double v = mantissa * std::pow(16.0, exponent - 64 - 6);
    return negative ? -v : v;
}
float ieee32(const std::uint8_t* p) {
    const std::uint32_t bits = be32(p);
    float f = 0;
    std::memcpy(&f, &bits, 4);
    return f;
}

// Fills `values` from a simply packed bit stream; absent points (bitmap) stay missing.
bool unpack(const std::uint8_t* data, std::size_t bytes, int bits, double reference, double binary_scale, double decimal_scale, const std::uint8_t* bitmap,
            std::size_t points, std::vector<float>& values) {
    values.assign(points, kGribMissing);
    if (bits < 0 || bits > 32) return false;
    std::size_t present = points;
    if (bitmap != nullptr) {
        present = 0;
        for (std::size_t i = 0; i < points; ++i) present += (bitmap[i / 8] >> (7 - i % 8)) & 1;
    }
    if (bits > 0 && (present * static_cast<std::size_t>(bits) + 7) / 8 > bytes) return false;
    const double scale = std::pow(2.0, binary_scale) / std::pow(10.0, decimal_scale), ref = reference / std::pow(10.0, decimal_scale);
    if (bits == 16) {  // what ERA5-Land uses, over a billion points in all: byte-aligned
        std::size_t at = 0;
        for (std::size_t i = 0; i < points; ++i) {
            if (bitmap != nullptr && ((bitmap[i / 8] >> (7 - i % 8)) & 1) == 0) continue;
            values[i] = static_cast<float>(ref + static_cast<double>(be16(data + at)) * scale);
            at += 2;
        }
        return true;
    }
    std::size_t bit = 0;
    for (std::size_t i = 0; i < points; ++i) {
        if (bitmap != nullptr && ((bitmap[i / 8] >> (7 - i % 8)) & 1) == 0) continue;
        std::uint64_t raw = 0;
        for (int b = 0; b < bits; ++b, ++bit) raw = (raw << 1) | ((data[bit / 8] >> (7 - bit % 8)) & 1u);
        values[i] = static_cast<float>(ref + static_cast<double>(raw) * scale);
    }
    return true;
}

}  // namespace

bool GribField::is_2m_temperature() const {
    if (edition == 1) return table_or_discipline == 128 && parameter == 167;
    return table_or_discipline == 0 && category == 0 && parameter == 0;  // ECMWF 2t in GRIB 2: temperature at 2 m
}
bool GribField::is_total_precipitation() const {
    if (edition == 1) return table_or_discipline == 128 && parameter == 228;
    return table_or_discipline == 0 && category == 1 && (parameter == 8 || parameter == 52);
}

std::optional<GribReader> GribReader::open(const std::filesystem::path& file, std::string& error) {
    GribReader r;
    r.name_ = file.filename().generic_string();
    r.in_.open(file, std::ios::binary);
    if (!r.in_) {
        error = r.name_ + ": cannot open";
        return std::nullopt;
    }
    r.in_.seekg(0, std::ios::end);
    r.size_ = static_cast<std::uint64_t>(r.in_.tellg());
    if (r.size_ < 8) {
        error = r.name_ + ": too short for GRIB";
        return std::nullopt;
    }
    r.in_.seekg(0);
    return r;
}

std::optional<GribField> GribReader::next(std::string& error) {
    error.clear();
    // ECMWF pads messages with zeros to a fixed block size.
    {
        std::vector<char> gap(4096);
        in_.clear();
        in_.seekg(static_cast<std::streamoff>(at_));
        while (at_ < size_) {
            in_.read(gap.data(), static_cast<std::streamsize>(gap.size()));
            const std::size_t got = static_cast<std::size_t>(in_.gcount());
            std::size_t zeros = 0;
            while (zeros < got && gap[zeros] == 0) ++zeros;
            at_ += zeros;
            if (zeros < got || got == 0) break;
        }
    }
    if (at_ >= size_) return std::nullopt;
    auto fail = [&](const std::string& why) -> std::optional<GribField> {
        error = name_ + " at byte " + std::to_string(at_) + ": " + why;
        return std::nullopt;
    };
    std::uint8_t head[16];
    in_.clear();
    in_.seekg(static_cast<std::streamoff>(at_));
    in_.read(reinterpret_cast<char*>(head), 16);
    if (static_cast<std::size_t>(in_.gcount()) < 8 || std::memcmp(head, "GRIB", 4) != 0) return fail("not a GRIB message");
    const int edition = head[7];
    std::uint64_t length = 0;
    if (edition == 1) {
        length = be24(head + 4);
    } else if (edition == 2) {
        if (in_.gcount() < 16) return fail("truncated header");
        length = be64(head + 8);
    } else {
        return fail("unsupported GRIB edition " + std::to_string(edition));
    }
    if (length < 24 || length > size_ - at_) return fail("message longer than the file (incomplete download?)");
    std::vector<std::uint8_t> m(static_cast<std::size_t>(length));
    in_.seekg(static_cast<std::streamoff>(at_));
    in_.read(reinterpret_cast<char*>(m.data()), static_cast<std::streamsize>(length));
    if (!in_) return fail("cannot read the message");
    if (std::memcmp(m.data() + length - 4, "7777", 4) != 0) return fail("no end marker (damaged message)");

    GribField f;
    f.edition = edition;
    if (edition == 1) {
        std::size_t at = 8;
        auto need = [&](std::size_t n) { return at + n <= length; };
        if (!need(28)) return fail("short product section");
        const std::uint8_t* pds = m.data() + at;
        const std::size_t pds_len = be24(pds);
        if (pds_len < 28 || !need(pds_len)) return fail("bad product section");
        f.table_or_discipline = pds[3];
        f.parameter = pds[8];
        const int flags = pds[7];
        const int year_of_century = pds[12], century = pds[24];
        f.year = (century - 1) * 100 + year_of_century;
        f.month = pds[13];
        f.day = pds[14];
        f.hour = pds[15];
        const int decimal = sm16(pds + 26);
        at += pds_len;
        if (!(flags & 0x80)) return fail("no grid section");
        if (!need(32)) return fail("short grid section");
        const std::uint8_t* gds = m.data() + at;
        const std::size_t gds_len = be24(gds);
        if (!need(gds_len) || gds_len < 32) return fail("bad grid section");
        if (gds[5] != 0) return fail("grid type " + std::to_string(gds[5]) + " is not regular latitude-longitude");
        f.ni = static_cast<int>(be16(gds + 6));
        f.nj = static_cast<int>(be16(gds + 8));
        f.first_lat = sm24(gds + 10) / 1000.0;
        f.first_lon = sm24(gds + 13) / 1000.0;
        f.step_lon = static_cast<int>(be16(gds + 23)) / 1000.0;
        f.step_lat = static_cast<int>(be16(gds + 25)) / 1000.0;
        if (!(gds[27] & 0x40)) f.step_lat = -f.step_lat;  // scanning: points go south unless the flag says north
        at += gds_len;
        if (f.ni <= 0 || f.nj <= 0) return fail("bad grid size");
        const std::size_t points = static_cast<std::size_t>(f.ni) * static_cast<std::size_t>(f.nj);
        const std::uint8_t* bitmap = nullptr;
        if (flags & 0x40) {
            if (!need(6)) return fail("short bitmap section");
            const std::uint8_t* bms = m.data() + at;
            const std::size_t bms_len = be24(bms);
            if (!need(bms_len) || bms_len < 6 + (points + 7) / 8) return fail("bad bitmap section");
            if (be16(bms + 4) != 0) return fail("predefined bitmap not supported");
            bitmap = bms + 6;
            at += bms_len;
        }
        if (!need(11)) return fail("short data section");
        const std::uint8_t* bds = m.data() + at;
        const std::size_t bds_len = be24(bds);
        if (!need(bds_len) || bds_len < 11) return fail("bad data section");
        if (bds[3] & 0xC0) return fail("only simple grid-point packing is read");
        const int binary = sm16(bds + 4);
        const double reference = ibm32(bds + 6);
        if (!unpack(bds + 11, bds_len - 11, bds[10], reference, binary, decimal, bitmap, points, f.values)) return fail("damaged data section");
        return (at_ += length, std::optional<GribField>(std::move(f)));
    }
    // Edition 2: sections with a length and a number.
    f.table_or_discipline = head[6];
    std::size_t at = 16, points = 0;
    int bits = 0;
    double reference = 0, binary = 0, decimal = 0;
    const std::uint8_t* bitmap = nullptr;
    const std::uint8_t* data = nullptr;
    std::size_t data_len = 0;
    while (at + 5 <= length - 4) {
        const std::size_t len = be32(m.data() + at);
        if (len < 5 || at + len > length) return fail("bad section length");
        const std::uint8_t* s = m.data() + at;
        switch (s[4]) {
            case 1:
                if (len < 19) return fail("short identification section");
                f.year = static_cast<int>(be16(s + 12));
                f.month = s[14];
                f.day = s[15];
                f.hour = s[16];
                break;
            case 3:
                if (len < 72) return fail("short grid section");
                if (be16(s + 12) != 0) return fail("grid template " + std::to_string(be16(s + 12)) + " is not regular latitude-longitude");
                f.ni = static_cast<int>(be32(s + 30));
                f.nj = static_cast<int>(be32(s + 34));
                f.first_lat = sm32(s + 46) / 1e6;
                f.first_lon = sm32(s + 50) / 1e6;
                f.step_lon = static_cast<int>(be32(s + 63)) / 1e6;
                f.step_lat = static_cast<int>(be32(s + 67)) / 1e6;
                if (!(s[71] & 0x40)) f.step_lat = -f.step_lat;
                if (f.ni <= 0 || f.nj <= 0) return fail("bad grid size");
                points = static_cast<std::size_t>(f.ni) * static_cast<std::size_t>(f.nj);
                break;
            case 4:
                if (len < 11) return fail("short product section");
                f.category = s[9];
                f.parameter = s[10];
                break;
            case 5:
                if (len < 21) return fail("short representation section");
                if (be16(s + 9) != 0) return fail("packing template " + std::to_string(be16(s + 9)) + " is not simple packing");
                reference = ieee32(s + 11);
                binary = sm16(s + 15);
                decimal = sm16(s + 17);
                bits = s[19];
                break;
            case 6:
                if (len < 6) return fail("short bitmap section");
                if (s[5] == 0) {
                    if (points == 0 || len < 6 + (points + 7) / 8) return fail("bad bitmap section");
                    bitmap = s + 6;
                } else if (s[5] != 255) {
                    return fail("predefined bitmap not supported");
                }
                break;
            case 7:
                data = s + 5;
                data_len = len - 5;
                break;
            default:
                break;
        }
        at += len;
    }
    if (points == 0 || data == nullptr) return fail("message without grid or data");
    if (!unpack(data, data_len, bits, reference, binary, decimal, bitmap, points, f.values)) return fail("damaged data section");
    at_ += length;
    return f;
}

}  // namespace aeternum::geodata
