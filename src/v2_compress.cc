#include "v2_compress.h"

#include <algorithm>
#include <cstdint>
#include <vector>

#include "v2_codec.h"
#include "v2_common.h"
#include "v2_lz.h"

namespace huffman {
namespace v2 {

namespace {

struct BlockCandidate {
    BlockMode mode = BlockMode::Stored;
    std::vector<unsigned char> table;
    std::vector<unsigned char> payload;

    std::size_t cost() const { return table.size() + payload.size(); }
};

void append_varint(std::vector<unsigned char> &out, std::uint32_t value)
{
    while (value >= 0x80u) {
        out.push_back(static_cast<unsigned char>((value & 0x7Fu) | 0x80u));
        value >>= 7;
    }
    out.push_back(static_cast<unsigned char>(value));
}

bool encode_stored(const unsigned char *data, std::size_t raw_len, BlockCandidate &candidate)
{
    candidate.mode = BlockMode::Stored;
    candidate.table.clear();
    candidate.payload.assign(data, data + raw_len);
    return true;
}

bool encode_rle(const unsigned char *data, std::size_t raw_len, BlockCandidate &candidate)
{
    candidate.mode = BlockMode::Rle;
    candidate.table.clear();
    candidate.payload.clear();
    candidate.payload.reserve(raw_len / 2 + 16);

    std::size_t i = 0;
    while (i < raw_len) {
        const unsigned char value = data[i];
        std::size_t j = i + 1;
        while (j < raw_len && data[j] == value)
            ++j;
        candidate.payload.push_back(value);
        append_varint(candidate.payload, static_cast<std::uint32_t>(j - i));
        i = j;
    }
    return true;
}

bool encode_huffman(const unsigned char *data, std::size_t raw_len, BlockCandidate &candidate)
{
    std::uint32_t freq[kLiteralSymbols] = {0};
    for (std::size_t i = 0; i < raw_len; ++i)
        ++freq[data[i]];

    HuffmanCode code;
    if (!code.build(freq, kLiteralSymbols))
        return false;

    candidate.mode = BlockMode::Huffman;
    candidate.table.clear();
    serialize_lengths(candidate.table, code.lengths);

    candidate.payload.clear();
    candidate.payload.reserve(raw_len);
    BitWriter writer(candidate.payload);
    for (std::size_t i = 0; i < raw_len; ++i) {
        const unsigned int len = code.lengths[data[i]];
        if (len == 0)
            return false;
        writer.write_bits(reverse_code_bits(code.codes[data[i]], len), len);
    }
    writer.flush();
    return true;
}

bool encode_lz(const unsigned char *data, std::size_t raw_len, BlockCandidate &candidate)
{
    LzResult lz;
    if (!lz_tokenize(data, raw_len, lz) || !lz.has_match)
        return false;

    HuffmanCode litlen_code;
    HuffmanCode distance_code;
    if (!litlen_code.build(lz.litlen_freq, kLitLenSymbols))
        return false;
    if (!distance_code.build(lz.distance_freq, kDistanceCodes))
        return false;

    candidate.mode = BlockMode::Lz;
    candidate.table.clear();
    serialize_lengths(candidate.table, litlen_code.lengths);
    serialize_lengths(candidate.table, distance_code.lengths);

    candidate.payload.clear();
    candidate.payload.reserve(raw_len / 2 + 64);
    BitWriter writer(candidate.payload);
    for (std::size_t i = 0; i < lz.tokens.size(); ++i) {
        const LzToken &token = lz.tokens[i];
        if (token.litlen >= kLitLenSymbols)
            return false;
        const unsigned int lit_len = litlen_code.lengths[token.litlen];
        if (lit_len == 0)
            return false;
        writer.write_bits(reverse_code_bits(litlen_code.codes[token.litlen], lit_len), lit_len);

        if (token.litlen >= kLiteralSymbols) {
            if (token.distance_code >= kDistanceCodes)
                return false;
            const unsigned int dist_len = distance_code.lengths[token.distance_code];
            if (dist_len == 0)
                return false;
            writer.write_bits(reverse_code_bits(distance_code.codes[token.distance_code], dist_len),
                              dist_len);
            if (token.extra_bits != 0)
                writer.write_bits(token.extra, token.extra_bits);
        }
    }
    writer.flush();
    return true;
}

bool encode_block(const unsigned char *data, std::size_t raw_len, BlockCandidate &best)
{
    if (!encode_stored(data, raw_len, best))
        return false;

    BlockCandidate candidate;
    if (encode_rle(data, raw_len, candidate) && candidate.cost() < best.cost())
        best = candidate;

    if (encode_huffman(data, raw_len, candidate) && candidate.cost() < best.cost())
        best = candidate;

    if (encode_lz(data, raw_len, candidate) && candidate.cost() < best.cost())
        best = candidate;

    return true;
}

} // namespace

Status write_archive(RWFile &input, unsigned long long input_size,
                     const std::string &file_type, const std::string &output_path)
{
    if (file_type.size() > kMaxFileTypeLength)
        return Status::InvalidArgument;
    if (!input.open_write_only(output_path.c_str()))
        return Status::OpenOutputFailed;

    Status status = write_archive_stream(input, input_size, file_type);
    if (status != Status::Ok)
        return status;
    if (!input.close_write())
        return Status::WriteFailed;
    return Status::Ok;
}

Status write_archive_stream(RWFile &input, unsigned long long input_size,
                            const std::string &file_type)
{
    if (file_type.size() > kMaxFileTypeLength)
        return Status::InvalidArgument;
    if (!input.rewind_read())
        return Status::ReadFailed;

    std::vector<unsigned char> header;
    header.insert(header.end(), kMagic, kMagic + 4);
    header.push_back(kVersion);
    header.push_back(0); // flags
    append_u64(header, input_size);
    header.push_back(static_cast<unsigned char>(file_type.size()));
    header.insert(header.end(), file_type.begin(), file_type.end());
    if (!input.write_bytes(header.data(), static_cast<unsigned int>(header.size())))
        return Status::WriteFailed;

    Crc32 crc;
    unsigned long long remaining = input_size;
    const std::size_t allocation = static_cast<std::size_t>(
        std::min<unsigned long long>(input_size, kBlockSize));
    std::vector<unsigned char> data(allocation);

    while (remaining > 0) {
        const unsigned int raw_len = static_cast<unsigned int>(
            std::min<unsigned long long>(remaining, kBlockSize));
        if (!input.read_specific_byte(data.data(), raw_len))
            return Status::ReadFailed;
        crc.update(data.data(), raw_len);

        BlockCandidate block;
        if (!encode_block(data.data(), raw_len, block))
            return Status::InvalidArgument;

        std::vector<unsigned char> encoded;
        encoded.reserve(kBlockHeaderBytes + block.table.size() + block.payload.size());
        append_u32(encoded, raw_len);
        append_u32(encoded, static_cast<std::uint32_t>(block.payload.size()));
        encoded.push_back(static_cast<unsigned char>(block.mode));
        encoded.insert(encoded.end(), block.table.begin(), block.table.end());
        encoded.insert(encoded.end(), block.payload.begin(), block.payload.end());
        if (!input.write_bytes(encoded.data(), static_cast<unsigned int>(encoded.size())))
            return Status::WriteFailed;

        remaining -= raw_len;
    }

    std::vector<unsigned char> footer;
    append_u32(footer, crc.value());
    if (!input.write_bytes(footer.data(), static_cast<unsigned int>(footer.size())))
        return Status::WriteFailed;
    return Status::Ok;
}

} // namespace v2
} // namespace huffman
