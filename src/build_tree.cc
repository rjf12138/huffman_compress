#include "build_tree.h"

#include <cstdint>
#include <vector>

void BuildTree::init_tree(std::size_t size)
{
    tree.assign(size, tree_node());
    for (std::size_t i = 0; i < tree.size(); ++i) {
        tree[i].flag = false;
        tree[i].data = 0;
    }
}

bool BuildTree::rebuild(const int code[], unsigned int len)
{
    if (code == nullptr || len < huffman::kAlphabetSize)
        return false;

    struct code_entry {
        unsigned int symbol;
        unsigned int depth;
        std::uint32_t bits;
    };
    std::vector<code_entry> entries;
    entries.reserve(len);

    unsigned int max_depth = 0;
    for (unsigned int i = 0; i < len; ++i) {
        std::uint32_t value = static_cast<std::uint32_t>(code[i]);
        if ((value & 0xFF000000u) != 0)
            return false;
        if ((value & 0x800000u) == 0) {
            if (value != 0)
                return false;
            continue;
        }
        if ((value & 0x00700000u) != 0)
            return false;

        unsigned int depth = (value & 0x0Fu) + 1;
        if (depth > huffman::kMaxCodeDepth)
            return false;
        entries.push_back(code_entry{i, depth, value});
        if (depth > max_depth)
            max_depth = depth;
    }
    if (entries.empty() || max_depth == 0)
        return false;

    const std::size_t node_count = static_cast<std::size_t>(1) << (max_depth + 1);
    init_tree(node_count);

    // 0=空、1=内部节点、2=叶节点，用于校验前缀码冲突
    std::vector<unsigned char> state(node_count, 0);

    for (std::size_t i = 0; i < entries.size(); ++i) {
        const code_entry &entry = entries[i];
        unsigned int pos = 1;
        for (unsigned int j = 0; j < entry.depth; ++j) {
            if (pos >= tree.size())
                return false;
            if (state[pos] == 2)
                return false;
            state[pos] = 1;

            const bool one = (entry.bits & (0x10u << j)) != 0;
            pos = pos * 2 + (one ? 1u : 0u);
        }

        if (pos >= tree.size())
            return false;
        if (state[pos] != 0)
            return false;
        state[pos] = 2;

        tree[pos].flag = true;
        tree[pos].data = static_cast<unsigned char>(entry.symbol);
    }
    return true;
}
