#ifndef HUFFMAN_V2_EXTRACT_H
#define HUFFMAN_V2_EXTRACT_H

#include <string>

#include "huffman.h"
#include "rwfile.h"

namespace huffman {
namespace v2 {

bool is_v2_magic(const unsigned char magic[4]);

// 以下两个函数调用时 rwf 已读过 4 字节 magic，位于 version 字段处。
Status inspect_archive_after_magic(RWFile &rwf, unsigned long long file_size, ArchiveInfo &info);
Status extract_archive_after_magic(RWFile &rwf, unsigned long long file_size,
                                   const std::string &output_path);

// 文件/内存共用：假设读源、写目标均已配置好，解块并校验 CRC，不 close。
Status extract_archive_after_magic_stream(RWFile &rwf, unsigned long long file_size);

} // namespace v2
} // namespace huffman

#endif
