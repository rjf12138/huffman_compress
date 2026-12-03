#ifndef EXTRACT_H
#define EXTRACT_H

#include <string>

#include "huffman.h"
#include "rwfile.h"

namespace huffman {
namespace internal {

struct ArchiveHeader {
    std::string file_type;
    int code_table[kAlphabetSize];
    unsigned long long payload_size;
};

// 从归档起始位置读取类型信息和 1024B 编码表，读取后文件指针停在位流开头。
Status read_archive_header(RWFile &rwf, unsigned long long file_size, ArchiveHeader &header);

// 旧 v1 归档的读取/解压（保持兼容）。
Status inspect_v1(const std::string &archive_path, ArchiveInfo &info);
Status extract_v1(const std::string &archive_path, const std::string &output_path);

// 文件/内存共用：假设读源、写目标均已配置好，解压后不 close。
Status extract_v1_stream(RWFile &rwf, unsigned long long file_size);

} // namespace internal
} // namespace huffman

#endif
