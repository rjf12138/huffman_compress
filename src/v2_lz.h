#ifndef HUFFMAN_V2_LZ_H
#define HUFFMAN_V2_LZ_H

#include <cstddef>
#include <cstdint>
#include <vector>

#include "v2_common.h"

namespace huffman {
namespace v2 {

struct LzToken {
    std::uint16_t litlen;        // <256: 字面量；>=256: 长度符号（长度 = litlen - 256 + 3）
    std::uint8_t distance_code;  // 0..16
    std::uint8_t extra_bits;     // 距离额外位数
    std::uint16_t extra;         // 距离额外位值
};

struct LzResult {
    std::vector<LzToken> tokens;
    std::uint32_t litlen_freq[kLitLenSymbols];
    std::uint32_t distance_freq[kDistanceCodes];
    bool has_match;
};

bool lz_tokenize(const unsigned char *data, std::size_t size, LzResult &result);

void encode_distance(std::uint16_t distance, std::uint8_t &code,
                     std::uint8_t &extra_bits, std::uint16_t &extra);
bool decode_distance(std::uint8_t code, std::uint32_t extra, std::uint16_t &distance);

} // namespace v2
} // namespace huffman

#endif
