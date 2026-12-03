#include "v2_extract.h"

#include <algorithm>
#include <cstdint>
#include <vector>

#include "extract.h"
#include "file_util.h"
#include "v2_codec.h"
#include "v2_common.h"
#include "v2_lz.h"

namespace huffman {
namespace v2 {

namespace {

struct FileHeader {
    std::string file_type;
    unsigned long long original_size;
    unsigned long long header_size;
};

bool read_u64(RWFile &rwf, std::uint64_t &value)
{
    unsigned char bytes[8];
    if (!rwf.read_specific_byte(bytes, 8))
        return false;
    value = 0;
    for (int i = 0; i < 8; ++i)
        value |= static_cast<std::uint64_t>(bytes[i]) << (8 * i);
    return true;
}

bool read_header(RWFile &rwf, unsigned long long file_size, FileHeader &header)
{
    unsigned char version = 0;
    unsigned char flags = 0;
    if (!rwf.read_specific_byte(&version, 1) || !rwf.read_specific_byte(&flags, 1))
        return false;
    if (version != kVersion || flags != 0)
        return false;

    std::uint64_t original_size = 0;
    if (!read_u64(rwf, original_size))
        return false;

    unsigned char type_len = 0;
    if (!rwf.read_specific_byte(&type_len, 1) || type_len > kMaxFileTypeLength)
        return false;

    std::string file_type(type_len, '\0');
    if (type_len > 0 &&
        !rwf.read_specific_byte(reinterpret_cast<unsigned char *>(&file_type[0]), type_len))
        return false;
    for (std::size_t i = 0; i < file_type.size(); ++i) {
        unsigned char ch = static_cast<unsigned char>(file_type[i]);
        if (ch < 0x20 || ch == 0x7F || ch == '/' || ch == '\\')
            return false;
    }

    const unsigned long long header_size = kFileHeaderFixed + type_len;
    if (file_size < header_size + 4)
        return false;

    header.file_type.swap(file_type);
    header.original_size = original_size;
    header.header_size = header_size;
    return true;
}

bool read_lengths(RWFile &rwf, std::size_t n, std::vector<std::uint8_t> &lengths)
{
    unsigned char encoding = 0;
    if (!rwf.read_specific_byte(&encoding, 1))
        return false;

    lengths.assign(n, 0);
    if (encoding == 0) {
        if (n > 0 && !rwf.read_specific_byte(lengths.data(), static_cast<unsigned int>(n)))
            return false;
        for (std::size_t i = 0; i < n; ++i) {
            if (lengths[i] > kMaxCodeBits)
                return false;
        }
        return true;
    }
    if (encoding == 2) {
        const std::size_t bitmap_bytes = (n + 7) / 8;
        std::vector<unsigned char> bitmap(bitmap_bytes, 0);
        if (bitmap_bytes > 0 && !rwf.read_specific_byte(bitmap.data(), static_cast<unsigned int>(bitmap_bytes)))
            return false;
        for (std::size_t i = 0; i < n; ++i) {
            if ((bitmap[i / 8] & (1u << (i % 8))) == 0)
                continue;
            unsigned char value = 0;
            if (!rwf.read_specific_byte(&value, 1) || value > kMaxCodeBits)
                return false;
            lengths[i] = value;
        }
        return true;
    }

    if (encoding != 1)
        return false;

    unsigned char pair_bytes[2];
    if (!rwf.read_specific_byte(pair_bytes, 2))
        return false;
    const std::size_t pairs = static_cast<std::size_t>(pair_bytes[0]) |
                              (static_cast<std::size_t>(pair_bytes[1]) << 8);
    if (pairs > n)
        return false;

    std::size_t written = 0;
    for (std::size_t i = 0; i < pairs; ++i) {
        unsigned char value = 0;
        unsigned char count = 0;
        if (!rwf.read_specific_byte(&value, 1) || !rwf.read_specific_byte(&count, 1))
            return false;
        if (value > kMaxCodeBits || count == 0 || count > n - written)
            return false;
        for (std::size_t k = 0; k < count; ++k)
            lengths[written++] = value;
    }
    return written == n;
}

bool read_payload(RWFile &rwf, std::uint32_t comp_len, std::vector<unsigned char> &payload)
{
    if (comp_len > kBlockSize * 4 + 4096)
        return false;
    payload.resize(comp_len);
    if (comp_len > 0 && !rwf.read_specific_byte(payload.data(), comp_len))
        return false;
    return true;
}

Status decode_huffman(const std::vector<std::uint8_t> &lengths,
                      const std::vector<unsigned char> &payload,
                      std::uint32_t raw_len, std::vector<unsigned char> &out)
{
    HuffmanDecoder decoder;
    if (!decoder.build(lengths))
        return Status::InvalidFormat;

    BitReader reader(payload.data(), payload.size());
    out.resize(raw_len);
    for (std::uint32_t i = 0; i < raw_len; ++i) {
        std::uint16_t symbol = 0;
        if (!decoder.decode(reader, symbol) || symbol >= kLiteralSymbols)
            return Status::CorruptedData;
        out[i] = static_cast<unsigned char>(symbol);
    }
    return Status::Ok;
}

Status decode_lz(const std::vector<std::uint8_t> &litlen_lengths,
                 const std::vector<std::uint8_t> &distance_lengths,
                 const std::vector<unsigned char> &payload,
                 std::uint32_t raw_len, std::vector<unsigned char> &out)
{
    HuffmanDecoder litlen_decoder;
    HuffmanDecoder distance_decoder;
    if (!litlen_decoder.build(litlen_lengths) || !distance_decoder.build(distance_lengths))
        return Status::InvalidFormat;

    BitReader reader(payload.data(), payload.size());
    out.clear();
    out.reserve(raw_len);

    while (out.size() < raw_len) {
        std::uint16_t symbol = 0;
        if (!litlen_decoder.decode(reader, symbol))
            return Status::CorruptedData;

        if (symbol < kLiteralSymbols) {
            out.push_back(static_cast<unsigned char>(symbol));
            continue;
        }
        if (symbol >= kLitLenSymbols)
            return Status::CorruptedData;

        const std::size_t length = static_cast<std::size_t>(symbol - kLiteralSymbols) + kMinMatch;
        std::uint16_t distance_code = 0;
        if (!distance_decoder.decode(reader, distance_code) || distance_code >= kDistanceCodes)
            return Status::CorruptedData;

        const unsigned int extra_bits = kDistanceExtraBits[distance_code];
        std::uint32_t extra = 0;
        if (extra_bits != 0 && !reader.read(extra_bits, extra))
            return Status::CorruptedData;

        std::uint16_t distance = 0;
        if (!decode_distance(static_cast<std::uint8_t>(distance_code), extra, distance))
            return Status::CorruptedData;
        if (distance == 0 || distance > out.size())
            return Status::CorruptedData;
        if (length > raw_len - out.size())
            return Status::CorruptedData;

        const std::size_t start = out.size() - distance;
        for (std::size_t i = 0; i < length; ++i)
            out.push_back(out[start + i]);
    }
    return Status::Ok;
}

Status decode_rle(const std::vector<unsigned char> &payload,
                  std::uint32_t raw_len, std::vector<unsigned char> &out)
{
    out.clear();
    out.reserve(raw_len);
    std::size_t pos = 0;

    while (out.size() < raw_len) {
        if (pos >= payload.size())
            return Status::CorruptedData;
        const unsigned char value = payload[pos++];

        std::uint64_t count = 0;
        unsigned int shift = 0;
        for (;;) {
            if (pos >= payload.size() || shift >= 35)
                return Status::CorruptedData;
            const unsigned char byte = payload[pos++];
            count |= static_cast<std::uint64_t>(byte & 0x7Fu) << shift;
            if ((byte & 0x80u) == 0)
                break;
            shift += 7;
        }
        if (count == 0 || count > raw_len - out.size())
            return Status::CorruptedData;
        out.insert(out.end(), static_cast<std::size_t>(count), value);
    }
    return Status::Ok;
}

} // namespace

bool is_v2_magic(const unsigned char magic[4])
{
    return magic[0] == kMagic[0] && magic[1] == kMagic[1] &&
           magic[2] == kMagic[2] && magic[3] == kMagic[3];
}


Status inspect_archive_after_magic(RWFile &rwf, unsigned long long file_size, ArchiveInfo &info)
{
    FileHeader header;
    if (!read_header(rwf, file_size, header))
        return Status::InvalidFormat;

    info.file_type = header.file_type;
    info.format_version = 2;
    info.original_size = header.original_size;
    info.payload_size = file_size - header.header_size - 4;
    return Status::Ok;
}

Status extract_archive_after_magic(RWFile &rwf, unsigned long long file_size,
                                   const std::string &output_path)
{
    internal::TempOutput temp(output_path);
    if (!rwf.open_write_only(temp.path().c_str()))
        return Status::OpenOutputFailed;

    Status status = extract_archive_after_magic_stream(rwf, file_size);
    if (status != Status::Ok)
        return status;
    if (!rwf.close_write())
        return Status::WriteFailed;
    if (!temp.commit())
        return Status::WriteFailed;
    return Status::Ok;
}

Status extract_archive_after_magic_stream(RWFile &rwf, unsigned long long file_size)
{
    FileHeader header;
    if (!read_header(rwf, file_size, header))
        return Status::InvalidFormat;
    if (header.original_size == 0)
        return Status::InvalidFormat;
    if (file_size < header.header_size + kBlockHeaderBytes + 4)
        return Status::InvalidFormat;

    Crc32 crc;
    unsigned long long total = 0;
    while (total < header.original_size) {
        unsigned char block_header[kBlockHeaderBytes];
        if (!rwf.read_specific_byte(block_header, static_cast<unsigned int>(kBlockHeaderBytes)))
            return Status::InvalidFormat;

        const std::uint32_t raw_len = static_cast<std::uint32_t>(block_header[0]) |
                                      (static_cast<std::uint32_t>(block_header[1]) << 8) |
                                      (static_cast<std::uint32_t>(block_header[2]) << 16) |
                                      (static_cast<std::uint32_t>(block_header[3]) << 24);
        const std::uint32_t comp_len = static_cast<std::uint32_t>(block_header[4]) |
                                       (static_cast<std::uint32_t>(block_header[5]) << 8) |
                                       (static_cast<std::uint32_t>(block_header[6]) << 16) |
                                       (static_cast<std::uint32_t>(block_header[7]) << 24);
        const BlockMode mode = static_cast<BlockMode>(block_header[8]);

        if (raw_len == 0 || raw_len > kBlockSize ||
            total + raw_len > header.original_size || comp_len > kBlockSize * 4 + 4096)
            return Status::InvalidFormat;

        std::vector<unsigned char> out;
        Status status = Status::Ok;


        if (mode == BlockMode::Stored) {
            if (comp_len != raw_len)
                return Status::InvalidFormat;
            out.resize(raw_len);
            if (!rwf.read_specific_byte(out.data(), raw_len))
                return Status::InvalidFormat;
        } else if (mode == BlockMode::Rle) {
            std::vector<unsigned char> payload;
            if (!read_payload(rwf, comp_len, payload))
                return Status::InvalidFormat;
            status = decode_rle(payload, raw_len, out);
        } else if (mode == BlockMode::Huffman) {
            std::vector<std::uint8_t> lengths;
            if (!read_lengths(rwf, kLiteralSymbols, lengths))
                return Status::InvalidFormat;
            std::vector<unsigned char> payload;
            if (!read_payload(rwf, comp_len, payload))
                return Status::InvalidFormat;
            status = decode_huffman(lengths, payload, raw_len, out);
        } else if (mode == BlockMode::Lz) {
            std::vector<std::uint8_t> litlen_lengths;
            std::vector<std::uint8_t> distance_lengths;
            if (!read_lengths(rwf, kLitLenSymbols, litlen_lengths) ||
                !read_lengths(rwf, kDistanceCodes, distance_lengths))
                return Status::InvalidFormat;
            std::vector<unsigned char> payload;
            if (!read_payload(rwf, comp_len, payload))
                return Status::InvalidFormat;
            status = decode_lz(litlen_lengths, distance_lengths, payload, raw_len, out);
        } else {
            return Status::InvalidFormat;
        }

        if (status != Status::Ok)
            return status;
        if (out.size() != raw_len)
            return Status::CorruptedData;

        crc.update(out.data(), out.size());
        if (!rwf.write_bytes(out.data(), static_cast<unsigned int>(out.size())))
            return Status::WriteFailed;
        total += raw_len;
    }

    unsigned long long pos = 0;
    if (!rwf.tell_read(pos) || pos + 4 != file_size)
        return Status::InvalidFormat;
    unsigned char crc_bytes[4];
    if (!rwf.read_specific_byte(crc_bytes, 4))
        return Status::InvalidFormat;
    const std::uint32_t stored_crc = static_cast<std::uint32_t>(crc_bytes[0]) |
                                     (static_cast<std::uint32_t>(crc_bytes[1]) << 8) |
                                     (static_cast<std::uint32_t>(crc_bytes[2]) << 16) |
                                     (static_cast<std::uint32_t>(crc_bytes[3]) << 24);
    if (stored_crc != crc.value())
        return Status::CorruptedData;

    return Status::Ok;
}

} // namespace v2

Status inspect_archive(const std::string &archive_path, ArchiveInfo &info)
{
    if (archive_path.empty())
        return Status::InvalidArgument;

    RWFile rwf;
    if (!rwf.open_read_only(archive_path.c_str()))
        return Status::OpenInputFailed;

    unsigned long long file_size = 0;
    if (!rwf.file_length(file_size))
        return Status::ReadFailed;

    unsigned char magic[4];
    if (rwf.read_specific_byte(magic, 4) && v2::is_v2_magic(magic))
        return v2::inspect_archive_after_magic(rwf, file_size, info);

    return internal::inspect_v1(archive_path, info);
}

Status extract_file(const std::string &archive_path, const std::string &output_path)
{
    if (archive_path.empty() || output_path.empty())
        return Status::InvalidArgument;

    RWFile rwf;
    if (!rwf.open_read_only(archive_path.c_str()))
        return Status::OpenInputFailed;

    unsigned long long file_size = 0;
    if (!rwf.file_length(file_size))
        return Status::ReadFailed;

    unsigned char magic[4];
    if (rwf.read_specific_byte(magic, 4) && v2::is_v2_magic(magic))
        return v2::extract_archive_after_magic(rwf, file_size, output_path);

    return internal::extract_v1(archive_path, output_path);
}

Status extract_buffer(const unsigned char *archive, std::size_t archive_size,
                      std::string &output)
{
    if (archive == nullptr && archive_size != 0)
        return Status::InvalidArgument;
    if (archive_size == 0)
        return Status::InvalidFormat;

    std::vector<unsigned char> decoded;
    RWFile rwf;
    if (!rwf.open_memory_read(archive, archive_size))
        return Status::ReadFailed;
    if (!rwf.open_memory_write(decoded))
        return Status::WriteFailed;

    const unsigned long long file_size = archive_size;
    unsigned char magic[4];
    Status status;
    if (rwf.read_specific_byte(magic, 4) && v2::is_v2_magic(magic)) {
        status = v2::extract_archive_after_magic_stream(rwf, file_size);
    } else {
        rwf.rewind_read();
        status = internal::extract_v1_stream(rwf, file_size);
    }
    if (status != Status::Ok)
        return status;
    if (!rwf.close_write())
        return Status::WriteFailed;

    if (decoded.empty())
        output.clear();
    else
        output.assign(reinterpret_cast<const char *>(decoded.data()), decoded.size());
    return Status::Ok;
}

Status extract_buffer(const std::string &archive, std::string &output)
{
    return extract_buffer(reinterpret_cast<const unsigned char *>(archive.data()),
                          archive.size(), output);
}

Status extract_buffer(const std::vector<unsigned char> &archive,
                      std::vector<unsigned char> &output)
{
    std::string decoded;
    Status status = extract_buffer(archive.empty() ? nullptr : archive.data(),
                                   archive.size(), decoded);
    if (status != Status::Ok)
        return status;
    output.assign(decoded.begin(), decoded.end());
    return Status::Ok;
}

} // namespace huffman
