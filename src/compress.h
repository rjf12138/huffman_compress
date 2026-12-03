#ifndef COMPRESS_H
#define COMPRESS_H

#include <string>

#include "encode.h"
#include "huffman.h"
#include "rwfile.h"

/*
 * 压缩文件格式（与旧版保持兼容）：
 * | 1B 类型长度 | 类型字符串 | 1024B 编码表（256 x int32 小端） | 位流 | 1B 尾部标记 |
 */
class Compress {
public:
    Compress(Encode &codepara, RWFile &rwfpara, const std::string &file_type);

    // rwf 需已打开输入文件；本函数负责打开 output_path 并写入完整归档。
    huffman::Status compress(const std::string &output_path);

private:
    Encode &code;
    RWFile &rwf;
    std::string filetype;
};

#endif
