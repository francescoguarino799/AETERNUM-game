// zlib inflation for the GeoTIFF reader, from the decoder inside stb_image
// (third_party/stb, already used by the heraldry importer): no new dependency.
// STB_IMAGE_STATIC keeps this copy private to this file, so it cannot clash
// with the implementation compiled in heraldry.cpp.

#define STB_IMAGE_STATIC
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG  // the zlib decoder is part of the PNG decoder
#define STBI_NO_STDIO
#define STBI_NO_LINEAR
#define STBI_NO_HDR
#include <stb_image.h>

#include <climits>

#include "geodata/geotiff.hpp"

namespace aeternum::geodata {

bool inflate_zlib(const std::uint8_t* data, std::size_t size, std::vector<std::uint8_t>& out) {
    if (size > static_cast<std::size_t>(INT_MAX) || out.size() > static_cast<std::size_t>(INT_MAX)) return false;
    const int n = stbi_zlib_decode_buffer(reinterpret_cast<char*>(out.data()), static_cast<int>(out.size()), reinterpret_cast<const char*>(data),
                                          static_cast<int>(size));
    return n == static_cast<int>(out.size());
}

}  // namespace aeternum::geodata
