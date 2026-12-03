#include "v2_common.h"

namespace huffman {
namespace v2 {

namespace {

struct Crc32Table {
    std::uint32_t values[256];

    Crc32Table()
    {
        for (std::uint32_t i = 0; i < 256; ++i) {
            std::uint32_t c = i;
            for (int k = 0; k < 8; ++k)
                c = (c & 1u) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1);
            values[i] = c;
        }
    }
};

const Crc32Table &crc32_table()
{
    static const Crc32Table table;
    return table;
}

} // namespace

void append_u32(std::vector<unsigned char> &out, std::uint32_t value)
{
    out.push_back(static_cast<unsigned char>(value & 0xFFu));
    out.push_back(static_cast<unsigned char>((value >> 8) & 0xFFu));
    out.push_back(static_cast<unsigned char>((value >> 16) & 0xFFu));
    out.push_back(static_cast<unsigned char>((value >> 24) & 0xFFu));
}

void append_u64(std::vector<unsigned char> &out, std::uint64_t value)
{
    for (int i = 0; i < 8; ++i)
        out.push_back(static_cast<unsigned char>((value >> (8 * i)) & 0xFFu));
}

void Crc32::update(const unsigned char *data, std::size_t len)
{
    const Crc32Table &table = crc32_table();
    std::uint32_t c = state_;
    for (std::size_t i = 0; i < len; ++i)
        c = table.values[(c ^ data[i]) & 0xFFu] ^ (c >> 8);
    state_ = c;
}

} // namespace v2
} // namespace huffman
