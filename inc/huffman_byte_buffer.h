#ifndef HUFFMAN_BYTE_BUFFER_H
#define HUFFMAN_BYTE_BUFFER_H

// 可选适配层：让 basic::ByteBuffer 直接作为内存压缩的输入/输出。
//
// 该头文件依赖 pm 包 basic（头文件路径 <basic/byte_buffer.h>）：
//   pm pkg install basic -p MyApp
//
// 注意：basic::ByteBuffer::str() 以 C 字符串方式返回，遇到 NUL 会截断；
// 本适配层使用 data_size() + read_only() 按字节复制，二进制安全。
// ByteBuffer 是 1GB 上限的环形缓冲；大归档可能受其容量限制。

#include <basic/byte_buffer.h>

#include <cstddef>
#include <string>
#include <vector>

#include "huffman.h"

namespace huffman {
namespace internal {

inline bool copy_from_byte_buffer(basic::ByteBuffer &src,
                                  std::vector<unsigned char> &out)
{
    const ssize_t size = src.data_size();
    if (size < 0)
        return false;
    out.resize(static_cast<std::size_t>(size));
    if (size == 0)
        return true;
    const ssize_t copied = src.read_only(0, out.data(), size);
    return copied == size;
}

inline bool copy_to_byte_buffer(const std::vector<unsigned char> &in,
                                basic::ByteBuffer &dst)
{
    dst.clear();
    if (in.empty())
        return true;
    return dst.write_bytes(in.data(), static_cast<ssize_t>(in.size())) ==
           static_cast<ssize_t>(in.size());
}

} // namespace internal

inline Status compress_buffer(basic::ByteBuffer &input,
                              basic::ByteBuffer &archive,
                              const std::string &file_type = "")
{
    std::vector<unsigned char> raw;
    if (!internal::copy_from_byte_buffer(input, raw))
        return Status::ReadFailed;

    std::vector<unsigned char> archive_bytes;
    Status status = compress_buffer(raw, archive_bytes, file_type);
    if (status != Status::Ok)
        return status;
    if (!internal::copy_to_byte_buffer(archive_bytes, archive))
        return Status::WriteFailed;
    return Status::Ok;
}

inline Status extract_buffer(basic::ByteBuffer &archive,
                             basic::ByteBuffer &output)
{
    std::vector<unsigned char> archive_bytes;
    if (!internal::copy_from_byte_buffer(archive, archive_bytes))
        return Status::ReadFailed;

    std::vector<unsigned char> decoded;
    Status status = extract_buffer(archive_bytes, decoded);
    if (status != Status::Ok)
        return status;
    if (!internal::copy_to_byte_buffer(decoded, output))
        return Status::WriteFailed;
    return Status::Ok;
}

} // namespace huffman

#endif
