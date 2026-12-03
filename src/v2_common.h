#ifndef HUFFMAN_V2_COMMON_H
#define HUFFMAN_V2_COMMON_H

#include <cstddef>
#include <cstdint>
#include <vector>

namespace huffman {
namespace v2 {

// 新格式 v2（与旧 v1 归档不兼容，但解码器同时支持两种格式）
constexpr unsigned char kMagic[4] = {'H', 'U', 'F', '2'};
constexpr unsigned char kVersion = 2;

constexpr std::size_t kBlockSize = 1024 * 1024; // 每块原始字节数
constexpr std::size_t kMinMatch = 3;
constexpr std::size_t kMaxMatch = 258;
constexpr std::size_t kWindowSize = 65535;      // 块内可回溯的最大距离
constexpr std::size_t kLiteralSymbols = 256;
constexpr std::size_t kLitLenSymbols = 512;     // 0..255 字面量，256..511 长度 3..258
constexpr std::size_t kDistanceCodes = 17;      // log2 距离分档
constexpr unsigned int kMaxCodeBits = 32;       // canonical code 最多 32 位

constexpr std::size_t kFileHeaderFixed = 4 + 1 + 1 + 8 + 1; // magic/version/flags/orig_size/type_len
constexpr std::size_t kBlockHeaderBytes = 9;                // raw_len/comp_len/mode

enum class BlockMode : unsigned char {
    Stored = 0,
    Rle = 1,
    Huffman = 2,
    Lz = 3,
};

// 距离分档：code 0 -> distance 1；code 1 -> 2；code c>=2 -> [2^(c-1)+1, 2^c]
constexpr std::uint32_t kDistanceBase[kDistanceCodes] = {
    1, 2, 3, 5, 9, 17, 33, 65, 129, 257, 513, 1025, 2049, 4097, 8193, 16385, 32769
};
constexpr unsigned char kDistanceExtraBits[kDistanceCodes] = {
    0, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15
};

void append_u32(std::vector<unsigned char> &out, std::uint32_t value);
void append_u64(std::vector<unsigned char> &out, std::uint64_t value);

// CRC32（多项式 0xEDB88320），用于校验原始数据。
class Crc32 {
public:
    Crc32() : state_(0xFFFFFFFFu) {}
    void update(const unsigned char *data, std::size_t len);
    std::uint32_t value() const { return state_ ^ 0xFFFFFFFFu; }

private:
    std::uint32_t state_;
};

} // namespace v2
} // namespace huffman

#endif
