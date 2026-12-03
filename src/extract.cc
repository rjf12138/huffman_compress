#include "head.h"
#include "bit_operation.h"
#include "decode.h"
#include "extract.h"
#include "file_util.h"
#include "huffman_format.h"

namespace huffman {
namespace internal {

Status read_archive_header(RWFile &rwf, unsigned long long file_size, ArchiveHeader &header)
{
    unsigned char type_len = 0;
    if (!rwf.read_specific_byte(&type_len, 1))
        return Status::InvalidFormat;
    if (type_len > kMaxFileTypeLength)
        return Status::InvalidFormat;

    std::string file_type(type_len, '\0');
    if (type_len > 0) {
        if (!rwf.read_specific_byte(reinterpret_cast<unsigned char *>(&file_type[0]), type_len))
            return Status::InvalidFormat;
    }
    for (std::size_t i = 0; i < file_type.size(); ++i) {
        unsigned char ch = static_cast<unsigned char>(file_type[i]);
        if (ch < 0x20 || ch == 0x7F || ch == '/' || ch == '\\')
            return Status::InvalidFormat;
    }

    const unsigned long long header_size = 1ULL + type_len + format::kCodeTableBytes;
    if (file_size < header_size + 2) // 至少还要有 1 个数据字节 + 1 个尾部标记
        return Status::InvalidFormat;

    unsigned char raw[format::kCodeTableBytes];
    if (!rwf.read_specific_byte(raw, static_cast<unsigned int>(sizeof(raw))))
        return Status::InvalidFormat;

    for (std::size_t i = 0; i < kAlphabetSize; ++i) {
        std::uint32_t value = get_u32_le(raw + i * 4);
        header.code_table[i] = static_cast<int>(static_cast<std::int32_t>(value));
    }

    header.file_type.swap(file_type);
    header.payload_size = file_size - header_size;
    return Status::Ok;
}

} // namespace internal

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

    internal::ArchiveHeader header;
    Status status = internal::read_archive_header(rwf, file_size, header);
    if (status != Status::Ok)
        return status;

    info.file_type = header.file_type;
    info.payload_size = header.payload_size;
    return Status::Ok;
}

Status extract_file(const std::string &archive_path, const std::string &output_path)
{
    if (archive_path.empty() || output_path.empty())
        return Status::InvalidArgument;

    RWFile rwf;
    if (!rwf.open_read_only(archive_path.c_str()))
        return Status::OpenInputFailed;
    rwf.rewind_read();

    unsigned long long file_size = 0;
    if (!rwf.file_length(file_size))
        return Status::ReadFailed;

    internal::ArchiveHeader header;
    Status status = internal::read_archive_header(rwf, file_size, header);
    if (status != Status::Ok)
        return status;

    BuildTree bt;
    if (!bt.rebuild(header.code_table, kAlphabetSize))
        return Status::InvalidFormat;

    internal::TempOutput temp(output_path);
    if (!rwf.open_write_only(temp.path().c_str()))
        return Status::OpenOutputFailed;

    Decode decoder(bt, rwf);
    unsigned char buffer[RWSIZE];
    unsigned int len = 0;

    for (;;) {
        if (!rwf.read_from_file(buffer, len))
            return Status::ReadFailed;
        if (len == 0)
            return Status::InvalidFormat;

        unsigned long long pos = 0;
        if (!rwf.tell_read(pos) || pos > file_size)
            return Status::ReadFailed;
        unsigned long long remain = file_size - pos;

        if (remain == 0) {
            // 当前块就是最后一整块：倒数第二个字节是最后数据字节，
            // 最后一个字节是有效位数标记。
            if (len < 2)
                return Status::InvalidFormat;
            for (unsigned int i = 0; i + 2 < len; ++i) {
                status = decoder.decode(buffer[i], false, 8);
                if (status != Status::Ok)
                    return status;
            }
            unsigned int marker = buffer[len - 1];
            if (marker < 1 || marker > format::kMaxTailBits)
                return Status::InvalidFormat;
            status = decoder.decode(buffer[len - 2], true, marker);
            if (status != Status::Ok)
                return status;
            break;
        }

        if (remain == 1) {
            // 最后还剩一个字节（尾部标记），当前块最后一个字节是最后数据字节。
            if (len < 2)
                return Status::InvalidFormat;
            unsigned char marker = 0;
            if (!rwf.read_specific_byte(&marker, 1))
                return Status::ReadFailed;
            for (unsigned int i = 0; i + 1 < len; ++i) {
                status = decoder.decode(buffer[i], false, 8);
                if (status != Status::Ok)
                    return status;
            }
            if (marker < 1 || marker > format::kMaxTailBits)
                return Status::InvalidFormat;
            status = decoder.decode(buffer[len - 1], true, marker);
            if (status != Status::Ok)
                return status;
            break;
        }

        // 后面还有数据，当前块全部是完整数据字节。
        for (unsigned int i = 0; i < len; ++i) {
            status = decoder.decode(buffer[i], false, 8);
            if (status != Status::Ok)
                return status;
        }
    }

    if (!rwf.close_write())
        return Status::WriteFailed;
    if (!temp.commit())
        return Status::WriteFailed;
    return Status::Ok;
}

} // namespace huffman
