#ifndef HUFFMAN_V2_COMPRESS_H
#define HUFFMAN_V2_COMPRESS_H

#include <string>

#include "huffman.h"
#include "rwfile.h"

namespace huffman {
namespace v2 {

// input 需已打开并位于文件开头；本函数负责打开 output_path 并写入 v2 归档。
Status write_archive(RWFile &input, unsigned long long input_size,
                     const std::string &file_type, const std::string &output_path);

// 文件/内存共用：假设读写两端已经配置好，写入文件头、块和 CRC，不 close。
Status write_archive_stream(RWFile &io, unsigned long long input_size,
                            const std::string &file_type);

} // namespace v2
} // namespace huffman

#endif
