/*
    编码表格式：
    bit23        有效标志位（0x800000）
    bit4..       编码位，低位先写
    bit0..bit3   编码深度 - 1（最多 16 层）
*/
#ifndef ENCODE_H
#define ENCODE_H

#include "build_tree.h"
#include "huffman.h"

class Encode {
public:
    explicit Encode(BuildTree &btpara);

    // 遍历整棵树生成编码表；深度超过 16 时返回 DepthLimitExceeded
    huffman::Status encode();

    unsigned int max_depth() const { return max_depth_; }

    int code[huffman::kAlphabetSize];
    unsigned int root; // 指向树的根节点
    BuildTree &bt;

private:
    void walk_through_tree(int node, int code_t, unsigned int depth);

    unsigned int max_depth_;
    bool depth_exceeded_;
};

#endif
