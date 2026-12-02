#include "geodata/netcdf.hpp"

#include <algorithm>
#include <bit>
#include <cstring>
#include <stdexcept>

namespace aeternum::geodata {
namespace {

constexpr std::uint32_t kAbsent = 0, kDimensionTag = 10, kVariableTag = 11, kAttributeTag = 12;
constexpr int kChar = 2, kFloat = 5, kDouble = 6;

int type_size(int type) {
    switch (type) {
        case 1:
        case kChar: return 1;
        case 3: return 2;
        case 4:
        case kFloat: return 4;
        case kDouble: return 8;
        default: throw std::runtime_error("unknown NetCDF type " + std::to_string(type));
    }
}

class Header {
public:
    Header(std::vector<char> bytes, std::uint64_t file_size) : bytes_(std::move(bytes)), file_size_(file_size) {}
    std::uint32_t u32() {
        need(4);
        const auto* b = reinterpret_cast<const unsigned char*>(bytes_.data() + at_);
        at_ += 4;
        return (std::uint32_t{b[0]} << 24) | (std::uint32_t{b[1]} << 16) | (std::uint32_t{b[2]} << 8) | b[3];
    }
    std::uint64_t offset(bool wide) {
        if (!wide) return u32();
        const std::uint64_t high = u32();
        return (high << 32) | u32();
    }
    std::string name() {
        const std::uint32_t n = u32();
        if (n > 4096) throw std::runtime_error("name too long");
        return text(n);
    }
    std::string text(std::uint64_t n) {
        need(n);
        std::string s(bytes_.data() + at_, n);
        at_ += (n + 3) / 4 * 4;
        return s;
    }
    void skip(std::uint64_t n) {
        need(n);
        at_ += n;
    }
    // Attribute list: character values are kept, the others skipped.
    std::map<std::string, std::string> attributes() {
        std::map<std::string, std::string> out;
        const std::uint32_t tag = u32(), count = u32();
        if (tag == kAbsent && count == 0) return out;
        if (tag != kAttributeTag) throw std::runtime_error("bad attribute list");
        for (std::uint32_t i = 0; i < count; ++i) {
            const std::string key = name();
            const int type = static_cast<int>(u32());
            const std::uint32_t n = u32();
            if (type == kChar) {
                out[key] = text(n);
            } else {
                skip((n * static_cast<std::uint64_t>(type_size(type)) + 3) / 4 * 4);
            }
        }
        return out;
    }

private:
    void need(std::uint64_t n) const {
        if (n > bytes_.size() - at_ || n > file_size_) throw std::runtime_error("truncated NetCDF header");
    }
    std::vector<char> bytes_;
    std::uint64_t file_size_;
    std::size_t at_ = 0;
};

template <typename T, typename U>
void swap_into(const char* from, T* to, std::size_t n) {
    static_assert(sizeof(T) == sizeof(U));
    for (std::size_t i = 0; i < n; ++i) {
        U v{};
        std::memcpy(&v, from + i * sizeof(U), sizeof(U));
        if constexpr (std::endian::native == std::endian::little) {
            if constexpr (sizeof(U) == 4) {
                v = __builtin_bswap32(v);
            } else {
                v = __builtin_bswap64(v);
            }
        }
        std::memcpy(&to[i], &v, sizeof(U));
    }
}

}  // namespace

std::uint64_t NetCdf::dimension(const std::string& name) const {
    const auto it = dimensions_.find(name);
    return it == dimensions_.end() ? 0 : it->second;
}

const NetCdf::Variable* NetCdf::variable(const std::string& name) const {
    for (const Variable& v : variables_)
        if (v.name == name) return &v;
    return nullptr;
}

std::optional<NetCdf> NetCdf::open(const std::filesystem::path& path, std::string& error) {
    NetCdf out;
    out.path_ = path;
    out.in_.open(path, std::ios::binary);
    if (!out.in_) {
        error = "cannot open " + path.generic_string();
        return std::nullopt;
    }
    std::error_code ec;
    out.file_size_ = std::filesystem::file_size(path, ec);
    std::vector<char> bytes(static_cast<std::size_t>(std::min<std::uint64_t>(out.file_size_, 1u << 20)));
    out.in_.read(bytes.data(), static_cast<std::streamsize>(bytes.size()));
    try {
        if (bytes.size() < 8) throw std::runtime_error("file too short");
        if (std::memcmp(bytes.data(), "\x89HDF", 4) == 0) throw std::runtime_error("NetCDF-4 (HDF5) is not supported");
        if (std::memcmp(bytes.data(), "CDF", 3) != 0 || (bytes[3] != 1 && bytes[3] != 2)) throw std::runtime_error("not a classic NetCDF file");
        const bool wide = bytes[3] == 2;
        Header h(bytes, out.file_size_);
        h.skip(4);
        out.records_ = h.u32();
        std::vector<std::pair<std::string, std::uint64_t>> dims;
        std::uint32_t tag = h.u32(), count = h.u32();
        if (tag != kDimensionTag && !(tag == kAbsent && count == 0)) throw std::runtime_error("bad dimension list");
        for (std::uint32_t i = 0; i < count; ++i) {
            std::string name = h.name();
            const std::uint64_t length = h.u32();
            dims.emplace_back(name, length);
            out.dimensions_[name] = length == 0 ? out.records_ : length;
        }
        out.global_ = h.attributes();
        tag = h.u32();
        count = h.u32();
        if (tag != kVariableTag && !(tag == kAbsent && count == 0)) throw std::runtime_error("bad variable list");
        std::uint64_t record_size = 0;
        int record_variables = 0;
        for (std::uint32_t i = 0; i < count; ++i) {
            Variable v;
            v.name = h.name();
            const std::uint32_t rank = h.u32();
            for (std::uint32_t d = 0; d < rank; ++d) {
                const std::uint32_t id = h.u32();
                if (id >= dims.size()) throw std::runtime_error("bad dimension id");
                v.dimensions.push_back(dims[id].first);
                if (d == 0 && dims[id].second == 0) v.is_record = true;
            }
            v.text = h.attributes();
            v.type = static_cast<int>(h.u32());
            type_size(v.type);
            v.record_bytes = h.u32();
            v.begin = h.offset(wide);
            if (v.is_record) {
                record_size += v.record_bytes;
                ++record_variables;
            }
            out.variables_.push_back(std::move(v));
        }
        // A file with only one record variable has no padding between records.
        if (record_variables == 1) {
            for (const Variable& v : out.variables_)
                if (v.is_record) {
                    std::uint64_t exact = static_cast<std::uint64_t>(type_size(v.type));
                    for (std::size_t d = 1; d < v.dimensions.size(); ++d) exact *= out.dimension(v.dimensions[d]);
                    record_size = exact;
                }
        }
        out.record_size_ = record_size;
    } catch (const std::exception& e) {
        error = path.filename().generic_string() + ": " + e.what();
        return std::nullopt;
    }
    return out;
}

std::optional<std::vector<double>> NetCdf::read_all(const std::string& name, std::string& error) {
    const Variable* v = variable(name);
    if (v == nullptr || (v->type != kDouble && v->type != kFloat)) {
        error = name + ": no such numeric variable";
        return std::nullopt;
    }
    std::uint64_t n = 1;
    for (const std::string& d : v->dimensions) n *= dimension(d);
    if (v->is_record && v->dimensions.size() != 1) {
        error = name + ": not a one-dimensional record variable";
        return std::nullopt;
    }
    const auto width = static_cast<std::uint64_t>(type_size(v->type));
    std::vector<double> out(static_cast<std::size_t>(n));
    std::vector<char> raw(static_cast<std::size_t>(width));
    const auto put = [&](std::size_t i) {
        if (v->type == kDouble) {
            swap_into<double, std::uint64_t>(raw.data(), &out[i], 1);
        } else {
            float f = 0;
            swap_into<float, std::uint32_t>(raw.data(), &f, 1);
            out[i] = f;
        }
    };
    if (v->is_record) {
        for (std::uint64_t i = 0; i < n; ++i) {
            in_.clear();
            in_.seekg(static_cast<std::streamoff>(v->begin + i * record_size_));
            in_.read(raw.data(), static_cast<std::streamsize>(width));
            if (!in_) {
                error = name + ": cannot read record";
                return std::nullopt;
            }
            put(static_cast<std::size_t>(i));
        }
        return out;
    }
    in_.clear();
    in_.seekg(static_cast<std::streamoff>(v->begin));
    for (std::uint64_t i = 0; i < n; ++i) {
        in_.read(raw.data(), static_cast<std::streamsize>(width));
        if (!in_) {
            error = name + ": cannot read values";
            return std::nullopt;
        }
        put(static_cast<std::size_t>(i));
    }
    return out;
}

bool NetCdf::read_record(const std::string& name, std::uint64_t record, std::vector<float>& out, std::string& error) {
    const Variable* v = variable(name);
    if (v == nullptr || !v->is_record || v->type != kFloat || v->dimensions.size() != 3) {
        error = name + ": not a float field by record";
        return false;
    }
    if (record >= records_) {
        error = name + ": record out of range";
        return false;
    }
    const std::size_t n = static_cast<std::size_t>(dimension(v->dimensions[1]) * dimension(v->dimensions[2]));
    buffer_.resize(n * 4);
    out.resize(n);
    in_.clear();
    in_.seekg(static_cast<std::streamoff>(v->begin + record * record_size_));
    in_.read(buffer_.data(), static_cast<std::streamsize>(buffer_.size()));
    if (!in_) {
        error = name + ": truncated at record " + std::to_string(record);
        return false;
    }
    swap_into<float, std::uint32_t>(buffer_.data(), out.data(), n);
    return true;
}

}  // namespace aeternum::geodata
