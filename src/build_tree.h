#ifndef BUILD_TREE_H
#define BUILD_TREE_H

#include <cstddef>
#include <vector>

#include "huffman.h"
#include "rwfile.h"

// 压缩树中叶子节点的起始下标：tree[LEAF_NODE + byte]
constexpr unsigned int LEAF_NODE = 512;

// 编码树的每一个节点
struct tree_node {
    bool flag;                // 该节点是否可用
    unsigned long long cnt;   // 子孙节点的计数总和
    unsigned char data;       // 叶节点保存八位组具体的值
    int left_child;           // 指向左儿子位置，-1 表示无
    int right_child;          // 指向右儿子位置，-1 表示无
};

class BuildTree {
public:
    // 解码模式：树在 rebuild() 里按编码表实际深度动态分配
    BuildTree();
    // 压缩模式：分配 512 个叶子 + 255 个内部节点所需的空间
    explicit BuildTree(RWFile &rwfpara);

    BuildTree(const BuildTree &) = delete;
    BuildTree &operator=(const BuildTree &) = delete;

    // 根据 octet 频率构建 Huffman 树；成功后可 root() 取根节点
    bool build();
    // 根据归档中的 256 项编码表重建解码树（堆式索引，根为 1）
    bool rebuild(const int code[], unsigned int len);
    // 根节点位置（压缩树）
    unsigned int root() const { return parent; }

    std::vector<tree_node> tree;
    unsigned int parent = LEAF_NODE - 1;

private:
    void init_tree(std::size_t size);
    static void reset_node(tree_node &node);
    int find_min() const;
};

#endif
