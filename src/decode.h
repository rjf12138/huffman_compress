#ifndef DECODE_H
#define DECODE_H

#include "build_tree.h"
#include "huffman.h"
#include "rwfile.h"

class Decode {
public:
    Decode(BuildTree &btpara, RWFile &rwfpara);

    // 解码一个字节中的 len 位。is_end 为 true 时表示位流结束：
    // 会检查是否刚好停在叶节点边界，并刷新输出缓冲。
    huffman::Status decode(unsigned char code, bool is_end, unsigned int len);

    unsigned int node_pos;
    BuildTree &bt;
    RWFile &rwf;
};

#endif
