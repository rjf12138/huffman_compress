#include "head.h"
#include "bit_operation.h"
#include "compress.h"
#include "file_util.h"
#include "huffman_format.h"

namespace {

// 取路径最后一个扩展名；隐藏文件（.bashrc）和结尾的点不算扩展名。
std::string file_extension(const std::string &path)
{
    std::size_t slash = path.find_last_of("/\\");
    std::size_t base = (slash == std::string::npos) ? 0 : slash + 1;
    std::size_t dot = path.find_last_of('.');
    if (dot == std::string::npos || dot < base)
        return "";
    if (dot == base || dot + 1 == path.size())
        return "";
    return path.substr(dot + 1);
}

} // namespace

Compress::Compress(Encode &codepara, RWFile &rwfpara, const std::string &file_type)
    : code(codepara), rwf(rwfpara), filetype(file_type)
{
}

huffman::Status Compress::compress(const std::string &output_path)
{
    if (filetype.size() > huffman::kMaxFileTypeLength)
        return huffman::Status::InvalidArgument;
    if (!rwf.open_write_only(output_path.c_str()))
        return huffman::Status::OpenOutputFailed;

    const unsigned char type_len = static_cast<unsigned char>(filetype.size());
    if (!rwf.write_byte(type_len))
        return huffman::Status::WriteFailed;
    if (!filetype.empty() &&
        !rwf.write_bytes(reinterpret_cast<const unsigned char *>(filetype.data()),
                         static_cast<unsigned int>(filetype.size())))
        return huffman::Status::WriteFailed;

    // 编码表按小端写盘，避免依赖本机字节序
    unsigned char table[huffman::format::kCodeTableBytes];
    for (std::size_t i = 0; i < huffman::kAlphabetSize; ++i)
        put_u32_le(table + i * 4, static_cast<std::uint32_t>(code.code[i]));
    if (!rwf.write_bytes(table, static_cast<unsigned int>(sizeof(table))))
        return huffman::Status::WriteFailed;

    if (!rwf.rewind_read())
        return huffman::Status::ReadFailed;

    unsigned long long total = 0;
    if (!rwf.file_length(total))
        return huffman::Status::ReadFailed;

    unsigned char data = 0;
    unsigned char buffer[RWSIZE];
    unsigned int len = 0;
    unsigned int sd = 0;
    unsigned int sc = 0;

    for (;;) {
        if (!rwf.read_from_file(buffer, len))
            return huffman::Status::ReadFailed;

        for (unsigned int i = 0; i < len;) {
            int current = code.code[buffer[i]];
            // 若输入文件在统计频率之后被修改，可能出现没有编码的字节
            if ((current & 0x800000) == 0)
                return huffman::Status::ReadFailed;

            get_code(data, sd, current, sc);
            if (sd == 0) {
                if (!rwf.write_byte(data))
                    return huffman::Status::WriteFailed;
                data = 0;
            }
            if (sc == 0)
                ++i;
        }

        unsigned long long pos = 0;
        if (!rwf.tell_read(pos) || pos > total)
            return huffman::Status::ReadFailed;
        unsigned long long remain = total - pos;

        if (remain == 0) {
            if (sd != 0) {
                // 最后一个字节未写满：写入数据字节和有效位数
                if (!rwf.write_byte(data))
                    return huffman::Status::WriteFailed;
                if (!rwf.write_byte(static_cast<unsigned char>(sd)))
                    return huffman::Status::WriteFailed;
            } else {
                // 刚好按字节对齐：写 8，表示前一字节 8 位全部有效
                if (!rwf.write_byte(static_cast<unsigned char>(huffman::format::kAlignedTail)))
                    return huffman::Status::WriteFailed;
            }
            break;
        }

        if (len == 0)
            return huffman::Status::ReadFailed;
    }

    if (!rwf.close_write())
        return huffman::Status::WriteFailed;
    return huffman::Status::Ok;
}

namespace huffman {

Status compress_file(const std::string &input_path, const std::string &output_path)
{
    if (input_path.empty() || output_path.empty())
        return Status::InvalidArgument;

    RWFile rwf;
    if (!rwf.open_read_only(input_path.c_str()))
        return Status::OpenInputFailed;

    unsigned long long size = 0;
    if (!rwf.file_length(size))
        return Status::ReadFailed;
    if (size == 0)
        return Status::EmptyInput;

    if (!rwf.cnt_each_octet())
        return Status::ReadFailed;

    BuildTree bt(rwf);
    if (!bt.build())
        return Status::InvalidArgument;

    Encode ec(bt);
    Status status = ec.encode();
    if (status != Status::Ok)
        return status;

    std::string file_type = file_extension(input_path);
    if (file_type.size() > kMaxFileTypeLength)
        file_type.resize(kMaxFileTypeLength);

    internal::TempOutput temp(output_path);
    Compress compressor(ec, rwf, file_type);
    status = compressor.compress(temp.path());
    if (status != Status::Ok) {
        rwf.close_write();
        return status;
    }
    if (!temp.commit())
        return Status::WriteFailed;
    return Status::Ok;
}

} // namespace huffman
