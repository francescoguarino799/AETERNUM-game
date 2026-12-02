#include "world/climate_history.hpp"

#include <algorithm>
#include <array>
#include <cstring>
#include <fstream>
#include <iterator>
#include <set>
#include <stdexcept>
#include <type_traits>

namespace aeternum::world {
namespace {

constexpr std::array<char, 8> kMagic{'A', 'E', 'H', 'I', 'S', '\0', '\r', '\n'};
constexpr std::uint32_t kMaxString = 1u << 16;

std::uint64_t fnv1a(const std::uint8_t* data, std::size_t size) {
    std::uint64_t h = 14695981039346656037ULL;
    for (std::size_t i = 0; i < size; ++i) {
        h ^= data[i];
        h *= 1099511628211ULL;
    }
    return h;
}

struct Out {
    std::vector<std::uint8_t> bytes;
    template <typename T>
    void pod(const T& v) {
        static_assert(std::is_trivially_copyable_v<T>);
        const auto* p = reinterpret_cast<const std::uint8_t*>(&v);
        bytes.insert(bytes.end(), p, p + sizeof(T));
    }
    void str(const std::string& s) {
        pod(static_cast<std::uint32_t>(s.size()));
        bytes.insert(bytes.end(), s.begin(), s.end());
    }
};

class In {
public:
    In(const std::uint8_t* data, std::size_t size) : data_(data), size_(size) {}
    template <typename T>
    T pod() {
        if (sizeof(T) > size_ - at_) throw std::runtime_error("unexpected end of file");
        T v{};
        std::memcpy(&v, data_ + at_, sizeof(T));
        at_ += sizeof(T);
        return v;
    }
    std::string str() {
        const auto n = pod<std::uint32_t>();
        if (n > kMaxString || n > size_ - at_) throw std::runtime_error("string too long");
        std::string s(reinterpret_cast<const char*>(data_ + at_), n);
        at_ += n;
        return s;
    }
    void block(void* to, std::size_t n) {
        if (n > size_ - at_) throw std::runtime_error("unexpected end of file");
        std::memcpy(to, data_ + at_, n);
        at_ += n;
    }
    [[nodiscard]] std::size_t at() const { return at_; }

private:
    const std::uint8_t* data_;
    std::size_t size_, at_ = 0;
};

HistorySupport support_of(std::uint8_t remaining, double high_support_below, double no_reduction_from) {
    if (remaining == kNoHistoryRatio) return HistorySupport::Missing;
    const double r = remaining / 100.0;
    if (r < high_support_below) return HistorySupport::RelativelyHigh;
    return r < no_reduction_from ? HistorySupport::Mixed : HistorySupport::ModelDominated;
}

}  // namespace

const char* to_string(HistorySupport s) {
    switch (s) {
        case HistorySupport::Missing: return "missing";
        case HistorySupport::ModelDominated: return "mostly the model";
        case HistorySupport::Mixed: return "mixed";
        case HistorySupport::RelativelyHigh: return "relatively high";
    }
    return "?";
}

HistoryEra history_era(int year) {
    if (year <= 1657) return HistoryEra::ProxyAndDocumentary;
    return year <= 1850 ? HistoryEra::EarlyInstrumental : HistoryEra::Instrumental;
}

bool rain_trend_warning(int year) { return year >= 1801 && year <= 1900; }

const HistoryMonth* ClimateHistory::at(std::size_t province, int year, int month) const {
    if (province >= provinces.size() || year < first_year || year > last_year || month < 1 || month > 12) return nullptr;
    return &months[province * month_count() + static_cast<std::size_t>(year - first_year) * 12 + static_cast<std::size_t>(month - 1)];
}

HistorySupport ClimateHistory::temperature_support(const HistoryMonth& m) const {
    return m.temperature == kNoHistoryValue ? HistorySupport::Missing : support_of(m.temperature_remaining, high_support_below, no_reduction_from);
}

HistorySupport ClimateHistory::rain_support(const HistoryMonth& m) const {
    return m.rain == kNoHistoryValue ? HistorySupport::Missing : support_of(m.rain_remaining, high_support_below, no_reduction_from);
}

ClimateAnomaly year_anomaly(const ClimateHistory& history, std::size_t province, int year, HistorySupport least) {
    ClimateAnomaly out;
    for (int month = 1; month <= 12; ++month) {
        const HistoryMonth* m = history.at(province, year, month);
        if (m == nullptr) continue;
        const auto i = static_cast<std::size_t>(month - 1);
        if (history.temperature_support(*m) >= least && history.temperature_support(*m) != HistorySupport::Missing) out.temperature_c[i] = m->temperature / 100.0;
        if (history.rain_support(*m) >= least && history.rain_support(*m) != HistorySupport::Missing) out.rain_ratio[i] = m->rain / 1000.0;
    }
    return out;
}

std::string write_climate_history(const std::filesystem::path& path, const ClimateHistory& h) {
    if (h.months.size() != h.provinces.size() * h.month_count()) return "climate history: wrong number of months";
    Out o;
    o.bytes.insert(o.bytes.end(), kMagic.begin(), kMagic.end());
    o.pod(kClimateHistoryFormatVersion);
    o.pod(h.fingerprint);
    o.pod(h.climate_fingerprint);
    o.pod(static_cast<std::uint64_t>(h.sources.size()));
    for (const SourceRecord& s : h.sources) {
        o.str(s.id);
        o.str(s.version);
        o.str(s.licence);
        o.str(s.identity);
        o.pod(static_cast<std::uint8_t>(s.present ? 1 : 0));
    }
    o.str(h.baseline);
    o.str(h.resolution);
    o.str(h.citation);
    o.pod(static_cast<std::int32_t>(h.first_year));
    o.pod(static_cast<std::int32_t>(h.last_year));
    o.pod(h.high_support_below);
    o.pod(h.no_reduction_from);
    o.pod(static_cast<std::uint64_t>(h.provinces.size()));
    for (const HistoryProvince& p : h.provinces) {
        o.str(p.id);
        o.pod(p.source_cells);
    }
    const std::size_t head = o.bytes.size();
    o.bytes.resize(head + h.months.size() * sizeof(HistoryMonth));
    std::memcpy(o.bytes.data() + head, h.months.data(), h.months.size() * sizeof(HistoryMonth));
    o.pod(fnv1a(o.bytes.data(), o.bytes.size()));
    std::error_code ec;
    std::filesystem::create_directories(path.parent_path(), ec);
    const std::filesystem::path tmp = path.string() + ".tmp";
    {
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        if (!out) return "cannot write " + tmp.generic_string();
        out.write(reinterpret_cast<const char*>(o.bytes.data()), static_cast<std::streamsize>(o.bytes.size()));
        if (!out) return "cannot write " + tmp.generic_string();
    }
    std::filesystem::rename(tmp, path, ec);
    if (ec) return "cannot replace " + path.generic_string() + ": " + ec.message();
    return {};
}

std::optional<ClimateHistory> decode_climate_history(const std::vector<std::uint8_t>& bytes, std::string& error) {
    static_assert(sizeof(HistoryMonth) == 8);
    try {
        if (bytes.size() < kMagic.size() + 4 + 8) throw std::runtime_error("file too short");
        if (!std::equal(kMagic.begin(), kMagic.end(), bytes.begin())) throw std::runtime_error("not a climate history file");
        std::uint64_t stored = 0;
        std::memcpy(&stored, bytes.data() + bytes.size() - 8, 8);
        In in(bytes.data(), bytes.size() - 8);
        for (std::size_t i = 0; i < kMagic.size(); ++i) in.pod<char>();
        const auto version = in.pod<std::uint32_t>();
        if (version != kClimateHistoryFormatVersion) throw std::runtime_error("format version " + std::to_string(version) + " (expected " + std::to_string(kClimateHistoryFormatVersion) + ")");
        if (stored != fnv1a(bytes.data(), bytes.size() - 8)) throw std::runtime_error("checksum mismatch (damaged file)");
        ClimateHistory h;
        h.fingerprint = in.pod<std::uint64_t>();
        h.climate_fingerprint = in.pod<std::uint64_t>();
        const auto ns = in.pod<std::uint64_t>();
        if (ns > 64) throw std::runtime_error("too many sources");
        for (std::uint64_t i = 0; i < ns; ++i) {
            SourceRecord s;
            s.id = in.str();
            s.version = in.str();
            s.licence = in.str();
            s.identity = in.str();
            s.present = in.pod<std::uint8_t>() != 0;
            h.sources.push_back(std::move(s));
        }
        h.baseline = in.str();
        h.resolution = in.str();
        h.citation = in.str();
        h.first_year = in.pod<std::int32_t>();
        h.last_year = in.pod<std::int32_t>();
        if (h.first_year > h.last_year) throw std::runtime_error("period out of order");
        h.high_support_below = in.pod<double>();
        h.no_reduction_from = in.pod<double>();
        const auto np = in.pod<std::uint64_t>();
        if (np > 65535) throw std::runtime_error("too many provinces");
        std::set<std::string> ids;
        for (std::uint64_t i = 0; i < np; ++i) {
            HistoryProvince p;
            p.id = in.str();
            p.source_cells = in.pod<std::uint16_t>();
            if (p.id.empty() || !ids.insert(p.id).second) throw std::runtime_error("empty or duplicate province id '" + p.id + "'");
            h.provinces.push_back(std::move(p));
        }
        const std::size_t n = h.provinces.size() * h.month_count();
        if (n * sizeof(HistoryMonth) != bytes.size() - 8 - in.at()) throw std::runtime_error("wrong number of months");
        h.months.resize(n);
        in.block(h.months.data(), n * sizeof(HistoryMonth));
        for (const HistoryMonth& m : h.months)
            if (m.rain != kNoHistoryValue && m.rain < 0) throw std::runtime_error("negative rain factor");
        return h;
    } catch (const std::exception& e) {
        error = e.what();
        return std::nullopt;
    }
}

std::optional<ClimateHistory> read_climate_history(const std::filesystem::path& path, std::string& error) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        error = "cannot open " + path.generic_string();
        return std::nullopt;
    }
    in.seekg(0, std::ios::end);
    std::vector<std::uint8_t> bytes(static_cast<std::size_t>(in.tellg()));
    in.seekg(0);
    in.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    auto h = decode_climate_history(bytes, error);
    if (!h) error = path.filename().generic_string() + ": " + error;
    return h;
}

}  // namespace aeternum::world
