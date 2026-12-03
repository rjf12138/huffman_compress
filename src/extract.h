#ifndef EXTRACT_H
#define EXTRACT_H

#include <string>

#include "build_tree.h"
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

} // namespace internal
} // namespace huffman

#endif
