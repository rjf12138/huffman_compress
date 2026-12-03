#include "v2_codec.h"

#include <queue>
#include <utility>

namespace huffman {
namespace v2 {

namespace {

std::uint32_t mask_for_bits(unsigned int len)
{
    if (len == 0)
        return 0;
    if (len == 32)
        return 0xFFFFFFFFu;
    return (1u << len) - 1u;
}

struct HuffNode {
    std::uint64_t weight;
    int left;
    int right;
    int symbol;
    std::uint32_t order;
    int index;
};

struct HuffNodeCompare {
    bool operator()(const HuffNode &a, const HuffNode &b) const
    {
        if (a.weight != b.weight)
            return a.weight > b.weight;
        return a.order > b.order;
    }
};

bool build_codes_from_lengths(const std::vector<std::uint8_t> &lengths,
                              std::vector<std::uint32_t> &codes)
{
    unsigned int max_len = 0;
    for (std::size_t i = 0; i < lengths.size(); ++i) {
        if (lengths[i] > kMaxCodeBits)
            return false;
        if (lengths[i] > max_len)
            max_len = lengths[i];
    }
    if (max_len == 0)
        return false;

    std::vector<std::uint64_t> count(max_len + 1, 0);
    for (std::size_t i = 0; i < lengths.size(); ++i)
        ++count[lengths[i]];
    count[0] = 0;

    std::vector<std::uint64_t> next(max_len + 1, 0);
    std::uint64_t code = 0;
    for (unsigned int len = 1; len <= max_len; ++len) {
        code = (code + count[len - 1]) << 1;
        if (code > 0xFFFFFFFFULL)
            return false;
        next[len] = code;
    }

    codes.assign(lengths.size(), 0);
    for (std::size_t i = 0; i < lengths.size(); ++i) {
        if (lengths[i] == 0)
            continue;
        std::uint64_t value = next[lengths[i]]++;
        if (value > 0xFFFFFFFFULL)
            return false;
        codes[i] = static_cast<std::uint32_t>(value);
    }
    return true;
}

} // namespace

std::uint32_t reverse_code_bits(std::uint32_t value, unsigned int len)
{
    std::uint32_t result = 0;
    for (unsigned int i = 0; i < len; ++i) {
        result = (result << 1) | (value & 1u);
        value >>= 1;
    }
    return result;
}

void BitWriter::write_bits(std::uint32_t value, unsigned int len)
{
    if (len == 0)
        return;
    if (len > 32)
        len = 32;
    acc_ |= static_cast<std::uint64_t>(value & mask_for_bits(len)) << nbits_;
    nbits_ += len;
    while (nbits_ >= 8) {
        out_.push_back(static_cast<unsigned char>(acc_ & 0xFFu));
        acc_ >>= 8;
        nbits_ -= 8;
    }
}

void BitWriter::flush()
{
    if (nbits_ != 0) {
        out_.push_back(static_cast<unsigned char>(acc_ & 0xFFu));
        acc_ = 0;
        nbits_ = 0;
    }
}

bool BitReader::fill(unsigned int len)
{
    while (nbits_ < len && pos_ < size_) {
        acc_ |= static_cast<std::uint64_t>(data_[pos_++]) << nbits_;
        nbits_ += 8;
    }
    return nbits_ >= len;
}

bool BitReader::peek(unsigned int len, std::uint32_t &value)
{
    if (len == 0) {
        value = 0;
        return true;
    }
    if (len > 32 || !fill(len))
        return false;
    value = static_cast<std::uint32_t>(acc_ & mask(len));
    return true;
}

bool BitReader::read(unsigned int len, std::uint32_t &value)
{
    if (len == 0) {
        value = 0;
        return true;
    }
    if (len > 32 || !fill(len))
        return false;
    value = static_cast<std::uint32_t>(acc_ & mask(len));
    acc_ >>= len;
    nbits_ -= len;
    return true;
}

bool BitReader::skip(unsigned int len)
{
    std::uint32_t ignored = 0;
    return read(len, ignored);
}

bool HuffmanCode::build(const std::uint32_t *freq, std::size_t n)
{
    lengths.assign(n, 0);
    codes.assign(n, 0);
    if (n == 0)
        return false;

    std::vector<HuffNode> nodes;
    nodes.reserve(n * 2);
    std::priority_queue<HuffNode, std::vector<HuffNode>, HuffNodeCompare> queue;
    std::uint32_t order = 0;

    for (std::size_t i = 0; i < n; ++i) {
        if (freq[i] == 0)
            continue;
        HuffNode node;
        node.weight = freq[i];
        node.left = -1;
        node.right = -1;
        node.symbol = static_cast<int>(i);
        node.order = order++;
        node.index = static_cast<int>(nodes.size());
        nodes.push_back(node);
        queue.push(node);
    }

    if (queue.empty())
        return false;
    if (queue.size() == 1) {
        lengths[static_cast<std::size_t>(queue.top().symbol)] = 1;
        return build_codes_from_lengths(lengths, codes);
    }

    while (queue.size() > 1) {
        HuffNode a = queue.top();
        queue.pop();
        HuffNode b = queue.top();
        queue.pop();

        HuffNode parent;
        parent.weight = a.weight + b.weight;
        parent.left = a.index;
        parent.right = b.index;
        parent.symbol = -1;
        parent.order = order++;
        parent.index = static_cast<int>(nodes.size());
        nodes.push_back(parent);
        queue.push(parent);
    }

    const int root = queue.top().index;
    std::vector<std::pair<int, unsigned int> > stack;
    stack.push_back(std::make_pair(root, 0u));
    while (!stack.empty()) {
        std::pair<int, unsigned int> item = stack.back();
        stack.pop_back();
        const HuffNode &node = nodes[static_cast<std::size_t>(item.first)];
        if (node.left < 0 && node.right < 0) {
            unsigned int depth = item.second == 0 ? 1 : item.second;
            if (depth > kMaxCodeBits)
                return false;
            lengths[static_cast<std::size_t>(node.symbol)] =
                static_cast<std::uint8_t>(depth);
        } else {
            if (node.left >= 0)
                stack.push_back(std::make_pair(node.left, item.second + 1));
            if (node.right >= 0)
                stack.push_back(std::make_pair(node.right, item.second + 1));
        }
    }

    return build_codes_from_lengths(lengths, codes);
}

bool HuffmanDecoder::build(const std::vector<std::uint8_t> &lengths)
{
    lengths_ = lengths;
    const std::size_t n = lengths_.size();
    if (n == 0)
        return false;

    std::vector<std::uint16_t> counts(kMaxCodeBits + 1, 0);
    max_len_ = 0;
    for (std::size_t i = 0; i < n; ++i) {
        if (lengths_[i] > kMaxCodeBits)
            return false;
        if (lengths_[i] > max_len_)
            max_len_ = lengths_[i];
        ++counts[lengths_[i]];
    }
    if (max_len_ == 0)
        return false;

    first_code_.assign(kMaxCodeBits + 1, 0);
    count_.assign(kMaxCodeBits + 1, 0);
    len_start_.assign(kMaxCodeBits + 1, 0);
    symbols_.clear();
    symbols_.reserve(n);

    for (unsigned int len = 1; len <= max_len_; ++len) {
        len_start_[len] = static_cast<std::uint16_t>(symbols_.size());
        count_[len] = 0;
        for (std::size_t sym = 0; sym < n; ++sym) {
            if (lengths_[sym] == len) {
                symbols_.push_back(static_cast<std::uint16_t>(sym));
                ++count_[len];
            }
        }
    }

    std::uint64_t code = 0;
    for (unsigned int len = 1; len <= max_len_; ++len) {
        code = (code + count_[len - 1]) << 1;
        if (code > 0xFFFFFFFFULL)
            return false;
        first_code_[len] = static_cast<std::uint32_t>(code);
    }

    fast_.assign(1u << kFastBits, 0);
    for (unsigned int len = 1; len <= max_len_ && len <= kFastBits; ++len) {
        const unsigned int count = count_[len];
        const std::uint32_t start = len_start_[len];
        const std::uint32_t stride = 1u << len;
        for (unsigned int k = 0; k < count; ++k) {
            const std::uint16_t sym = symbols_[start + k];
            const std::uint32_t canonical = first_code_[len] + k;
            const std::uint32_t reversed = reverse_code_bits(canonical, len);
            const std::uint16_t entry =
                static_cast<std::uint16_t>((static_cast<std::uint16_t>(sym) << 4) |
                                           static_cast<std::uint16_t>(len));
            for (std::uint32_t idx = reversed; idx < (1u << kFastBits); idx += stride)
                fast_[idx] = entry;
        }
    }
    return true;
}


bool HuffmanDecoder::decode(BitReader &reader, std::uint16_t &symbol) const
{
    if (max_len_ == 0)
        return false;

    std::uint32_t peeked = 0;
    if (reader.peek(kFastBits, peeked)) {
        const std::uint16_t entry = fast_[peeked];
        if (entry != 0) {
            const unsigned int len = entry & 0x0Fu;
            if (reader.skip(len)) {
                symbol = static_cast<std::uint16_t>(entry >> 4);
                return true;
            }
        }
    }

    std::uint32_t code = 0;
    for (unsigned int len = 1; len <= max_len_; ++len) {
        std::uint32_t bit = 0;
        if (!reader.read(1, bit))
            return false;
        code = (code << 1) | bit;
        const std::uint16_t count = count_[len];
        if (count != 0) {
            const std::uint32_t first = first_code_[len];
            if (code >= first && code - first < count) {
                symbol = symbols_[len_start_[len] + (code - first)];
                return true;
            }
        }
    }
    return false;
}

void serialize_lengths(std::vector<unsigned char> &out,
                       const std::vector<std::uint8_t> &lengths)
{
    std::vector<std::pair<std::uint8_t, std::uint16_t> > pairs;
    for (std::size_t i = 0; i < lengths.size();) {
        std::uint8_t value = lengths[i];
        std::size_t j = i + 1;
        while (j < lengths.size() && lengths[j] == value && (j - i) < 255)
            ++j;
        pairs.push_back(std::make_pair(value, static_cast<std::uint16_t>(j - i)));
        i = j;
    }

    const std::size_t bitmap_bytes = (lengths.size() + 7) / 8;
    std::size_t used = 0;
    for (std::size_t i = 0; i < lengths.size(); ++i) {
        if (lengths[i] != 0)
            ++used;
    }

    const std::size_t raw_size = 1 + lengths.size();
    const std::size_t rle_size = 1 + 2 + pairs.size() * 2;
    const std::size_t bitmap_size = 1 + bitmap_bytes + used;

    if (bitmap_size < raw_size && bitmap_size < rle_size) {
        out.push_back(2);
        std::vector<unsigned char> bitmap(bitmap_bytes, 0);
        for (std::size_t i = 0; i < lengths.size(); ++i) {
            if (lengths[i] != 0)
                bitmap[i / 8] |= static_cast<unsigned char>(1u << (i % 8));
        }
        out.insert(out.end(), bitmap.begin(), bitmap.end());
        for (std::size_t i = 0; i < lengths.size(); ++i) {
            if (lengths[i] != 0)
                out.push_back(lengths[i]);
        }
    } else if (rle_size < raw_size) {
        out.push_back(1);
        out.push_back(static_cast<unsigned char>(pairs.size() & 0xFFu));
        out.push_back(static_cast<unsigned char>((pairs.size() >> 8) & 0xFFu));
        for (std::size_t i = 0; i < pairs.size(); ++i) {
            out.push_back(pairs[i].first);
            out.push_back(static_cast<unsigned char>(pairs[i].second));
        }
    } else {
        out.push_back(0);
        out.insert(out.end(), lengths.begin(), lengths.end());
    }
}

} // namespace v2
} // namespace huffman
