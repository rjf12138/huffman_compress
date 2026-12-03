#ifndef HUFFMAN_V2_CODEC_H
#define HUFFMAN_V2_CODEC_H

#include <cstddef>
#include <cstdint>
#include <vector>

#include "v2_common.h"

namespace huffman {
namespace v2 {

// LSB-first 位写入器，内部使用 64 位累加器。
class BitWriter {
public:
    explicit BitWriter(std::vector<unsigned char> &out)
        : out_(out), acc_(0), nbits_(0) {}

    void write_bits(std::uint32_t value, unsigned int len);
    void flush();

private:
    std::vector<unsigned char> &out_;
    std::uint64_t acc_;
    unsigned int nbits_;
};

// LSB-first 位读取器。
class BitReader {
public:
    BitReader(const unsigned char *data, std::size_t size)
        : data_(data), size_(size), pos_(0), acc_(0), nbits_(0) {}

    bool peek(unsigned int len, std::uint32_t &value);
    bool read(unsigned int len, std::uint32_t &value);
    bool skip(unsigned int len);

private:
    bool fill(unsigned int len);
    static std::uint32_t mask(unsigned int len)
    {
        if (len == 0)
            return 0;
        if (len == 32)
            return 0xFFFFFFFFu;
        return (1u << len) - 1u;
    }

    const unsigned char *data_;
    std::size_t size_;
    std::size_t pos_;
    std::uint64_t acc_;
    unsigned int nbits_;
};

// 由频率构造最优 Huffman 码长与 canonical code（MSB-first）。
struct HuffmanCode {
    std::vector<std::uint8_t> lengths;
    std::vector<std::uint32_t> codes;

    bool build(const std::uint32_t *freq, std::size_t n);
};

// canonical Huffman 解码器：12 位快表 + 长码慢路径。
class HuffmanDecoder {
public:
    static constexpr unsigned int kFastBits = 12;

    bool build(const std::vector<std::uint8_t> &lengths);
    bool decode(BitReader &reader, std::uint16_t &symbol) const;

private:
    std::vector<std::uint8_t> lengths_;
    std::vector<std::uint16_t> fast_; // (symbol << 4) | len；0 表示慢路径
    std::vector<std::uint32_t> first_code_;
    std::vector<std::uint16_t> count_;
    std::vector<std::uint16_t> len_start_;
    std::vector<std::uint16_t> symbols_;
    unsigned int max_len_ = 0;
};

// canonical code（MSB-first）转成 LSB-first 位流中应写入的低位表示。
std::uint32_t reverse_code_bits(std::uint32_t value, unsigned int len);

// 码长表：取 raw / RLE / bitmap 三种编码中最小的一种。
void serialize_lengths(std::vector<unsigned char> &out,
                       const std::vector<std::uint8_t> &lengths);

} // namespace v2
} // namespace huffman

#endif
