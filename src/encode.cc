#include "head.h"
#include "build_tree.h"
#include "bit_operation.h"
#include "encode.h"

Encode::Encode(BuildTree &btpara)
    : root(0), bt(btpara), max_depth_(0), depth_exceeded_(false)
{
    for (unsigned int i = 0; i < huffman::kAlphabetSize; ++i)
        code[i] = 0;
}

huffman::Status Encode::encode()
{
    for (unsigned int i = 0; i < huffman::kAlphabetSize; ++i)
        code[i] = 0;
    root = bt.root();
    max_depth_ = 0;
    depth_exceeded_ = false;

    if (root >= bt.tree.size())
        return huffman::Status::InvalidArgument;

    // 0x800000 既作为 "尚未压入第一位" 的哨兵，也作为有效编码标志
    walk_through_tree(static_cast<int>(root), 0x800000, 0);

    if (depth_exceeded_)
        return huffman::Status::DepthLimitExceeded;
    if (max_depth_ == 0)
        return huffman::Status::InvalidArgument;
    return huffman::Status::Ok;
}

void Encode::walk_through_tree(int node, int code_t, unsigned int depth)
{
    if (depth_exceeded_)
        return;
    if (node < 0 || static_cast<std::size_t>(node) >= bt.tree.size()) {
        depth_exceeded_ = true;
        return;
    }

    const tree_node &current = bt.tree[node];
    if (current.left_child == -1 && current.right_child == -1) {
        if (depth == 0 || depth > huffman::kMaxCodeDepth) {
            depth_exceeded_ = true;
            return;
        }
        code_t |= 0x800000; // 标记为有效编码
        code[current.data] = code_t;
        if (depth > max_depth_)
            max_depth_ = depth;
        return;
    }

    // 当前节点还有子节点，若继续向下会超过格式允许的深度，直接拒绝
    if (depth + 1 > huffman::kMaxCodeDepth) {
        depth_exceeded_ = true;
        return;
    }

    // 向左压入 0，向右压入 1
    if (current.left_child != -1)
        walk_through_tree(current.left_child, push_bit(code_t, false), depth + 1);
    if (current.right_child != -1)
        walk_through_tree(current.right_child, push_bit(code_t, true), depth + 1);
}
