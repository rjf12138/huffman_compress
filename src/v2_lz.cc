#include "v2_lz.h"

#include <algorithm>

namespace huffman {
namespace v2 {

namespace {

constexpr std::size_t kHashBits = 16;
constexpr std::size_t kHashSize = 1u << kHashBits;
constexpr unsigned int kMaxChain = 64;

class MatchFinder {
public:
    MatchFinder(const unsigned char *data, std::size_t size)
        : data_(data), size_(size), head_(kHashSize, -1), prev_(size, -1) {}

    void insert(std::size_t pos)
    {
        if (pos + 2 >= size_)
            return;
        const std::uint32_t h = hash(pos);
        prev_[pos] = head_[h];
        head_[h] = static_cast<std::int32_t>(pos);
    }

    std::pair<std::size_t, std::uint16_t> find(std::size_t pos) const
    {
        if (pos + 2 >= size_)
            return std::make_pair(std::size_t(0), std::uint16_t(0));

        const std::size_t max_len = std::min(kMaxMatch, size_ - pos);
        if (max_len < kMinMatch)
            return std::make_pair(std::size_t(0), std::uint16_t(0));

        std::int32_t cur = head_[hash(pos)];
        std::size_t best = 0;
        std::uint16_t best_distance = 0;
        unsigned int steps = 0;

        while (cur >= 0 && steps++ < kMaxChain) {
            const std::size_t candidate = static_cast<std::size_t>(cur);
            const std::size_t distance = pos - candidate;
            if (distance == 0 || distance > kWindowSize)
                break;

            if (best == 0 || data_[candidate + best] == data_[pos + best]) {
                std::size_t len = 0;
                while (len < max_len && data_[candidate + len] == data_[pos + len])
                    ++len;
                if (len > best) {
                    best = len;
                    best_distance = static_cast<std::uint16_t>(distance);
                    if (best == max_len)
                        break;
                }
            }
            cur = prev_[candidate];
        }

        if (best >= kMinMatch)
            return std::make_pair(best, best_distance);
        return std::make_pair(std::size_t(0), std::uint16_t(0));
    }

private:
    std::uint32_t hash(std::size_t pos) const
    {
        const std::uint32_t v = (static_cast<std::uint32_t>(data_[pos]) << 16) |
                                (static_cast<std::uint32_t>(data_[pos + 1]) << 8) |
                                static_cast<std::uint32_t>(data_[pos + 2]);
        return ((v * 2654435761u) >> (32 - kHashBits)) & (kHashSize - 1);
    }

    const unsigned char *data_;
    std::size_t size_;
    std::vector<std::int32_t> head_;
    std::vector<std::int32_t> prev_;
};

} // namespace

void encode_distance(std::uint16_t distance, std::uint8_t &code,
                     std::uint8_t &extra_bits, std::uint16_t &extra)
{
    extra_bits = 0;
    extra = 0;
    if (distance <= 1) {
        code = 0;
        return;
    }
    if (distance == 2) {
        code = 1;
        return;
    }

    unsigned int bits = 0;
    std::uint32_t value = static_cast<std::uint32_t>(distance) - 1;
    while (value != 0) {
        value >>= 1;
        ++bits;
    }
    // bits = floor(log2(distance-1)) + 1，距离 >=3 时 bits >=2
    code = static_cast<std::uint8_t>(bits);
    extra_bits = static_cast<std::uint8_t>(bits - 1);
    const std::uint32_t base = (1u << (bits - 1)) + 1u;
    extra = static_cast<std::uint16_t>(distance - base);
}

bool decode_distance(std::uint8_t code, std::uint32_t extra, std::uint16_t &distance)
{
    if (code >= kDistanceCodes)
        return false;
    const unsigned int bits = kDistanceExtraBits[code];
    if (bits < 32 && extra >= (1u << bits))
        return false;
    const std::uint32_t value = kDistanceBase[code] + extra;
    if (value == 0 || value > 65535)
        return false;
    distance = static_cast<std::uint16_t>(value);
    return true;
}

bool lz_tokenize(const unsigned char *data, std::size_t size, LzResult &result)
{
    result.tokens.clear();
    result.tokens.reserve(size);
    for (std::size_t i = 0; i < kLitLenSymbols; ++i)
        result.litlen_freq[i] = 0;
    for (std::size_t i = 0; i < kDistanceCodes; ++i)
        result.distance_freq[i] = 0;
    result.has_match = false;

    MatchFinder finder(data, size);
    std::size_t pos = 0;
    while (pos < size) {
        const std::pair<std::size_t, std::uint16_t> match = finder.find(pos);
        if (match.first >= kMinMatch) {
            std::size_t length = match.first;
            std::uint16_t distance = match.second;
            bool use_current = true;

            finder.insert(pos); // 让 pos 参与下一个位置的匹配

            const std::size_t limit = std::min(kMaxMatch, size - pos);
            if (length < limit && pos + 1 < size) {
                const std::pair<std::size_t, std::uint16_t> next = finder.find(pos + 1);
                if (next.first > length) {
                    use_current = false;
                    LzToken literal;
                    literal.litlen = data[pos];
                    literal.distance_code = 0;
                    literal.extra_bits = 0;
                    literal.extra = 0;
                    result.tokens.push_back(literal);
                    ++result.litlen_freq[literal.litlen];
                    ++pos;
                } else {
                    length = match.first;
                    distance = match.second;
                }
            }

            if (!use_current)
                continue;

            LzToken token;
            token.litlen = static_cast<std::uint16_t>(256 + length - kMinMatch);
            encode_distance(distance, token.distance_code, token.extra_bits, token.extra);
            result.tokens.push_back(token);
            ++result.litlen_freq[token.litlen];
            ++result.distance_freq[token.distance_code];
            result.has_match = true;

            const std::size_t end = pos + length;
            for (std::size_t i = pos + 1; i < end; ++i)
                finder.insert(i);
            pos = end;
        } else {
            finder.insert(pos);
            LzToken token;
            token.litlen = data[pos];
            token.distance_code = 0;
            token.extra_bits = 0;
            token.extra = 0;
            result.tokens.push_back(token);
            ++result.litlen_freq[token.litlen];
            ++pos;
        }
    }
    return true;
}

} // namespace v2
} // namespace huffman
