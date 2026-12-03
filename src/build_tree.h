#ifndef BUILD_TREE_H
#define BUILD_TREE_H

#include <cstddef>
#include <vector>

#include "huffman.h"

// v1 旧格式解码树节点：只需标记和叶节点字节。
// （v2 使用 canonical Huffman，不依赖这棵树。）
struct tree_node {
    bool flag;
    unsigned char data;
};

class BuildTree {
public:
    BuildTree() = default;

    BuildTree(const BuildTree &) = delete;
    BuildTree &operator=(const BuildTree &) = delete;

    // 根据 v1 归档中的 256 项编码表重建解码树（堆式索引，根为 1）。
    bool rebuild(const int code[], unsigned int len);

    std::vector<tree_node> tree;

private:
    void init_tree(std::size_t size);
};

#endif
