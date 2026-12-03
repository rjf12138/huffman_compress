#include "head.h"
#include "build_tree.h"

BuildTree::BuildTree()
{
    parent = LEAF_NODE - 1;
}

BuildTree::BuildTree(RWFile &rwfpara)
{
    parent = LEAF_NODE - 1;
    init_tree(LEAF_NODE + huffman::kAlphabetSize);

    for (unsigned int i = 0; i < huffman::kAlphabetSize; ++i) {
        if (rwfpara.octet[i] > 0) {
            tree_node &node = tree[LEAF_NODE + i];
            node.flag = true;
            node.cnt = rwfpara.octet[i];
            node.left_child = -1;
            node.right_child = -1;
            node.data = static_cast<unsigned char>(i);
        }
    }
}

void BuildTree::init_tree(std::size_t size)
{
    tree.assign(size, tree_node());
    for (std::size_t i = 0; i < tree.size(); ++i)
        reset_node(tree[i]);
}

void BuildTree::reset_node(tree_node &node)
{
    node.flag = false;
    node.cnt = 0;
    node.data = 0;
    node.left_child = 0;
    node.right_child = 0;
}

int BuildTree::find_min() const
{
    int best = -1;
    unsigned long long best_cnt = ~0ULL;
    for (std::size_t i = 1; i < tree.size(); ++i) {
        if (tree[i].flag && tree[i].cnt != 0 && tree[i].cnt < best_cnt) {
            best_cnt = tree[i].cnt;
            best = static_cast<int>(i);
        }
    }
    return best;
}

bool BuildTree::build()
{
    if (tree.size() < LEAF_NODE + huffman::kAlphabetSize)
        return false;

    parent = LEAF_NODE - 1;

    // 统计实际出现的字节种类数
    int active = 0;
    int only_leaf = -1;
    for (unsigned int i = 0; i < huffman::kAlphabetSize; ++i) {
        int index = static_cast<int>(LEAF_NODE + i);
        if (tree[index].flag) {
            ++active;
            only_leaf = index;
        }
    }
    if (active == 0)
        return false;

    // 只有一种字节时，构造一个单子节点的根，编码长度为 1。
    // 旧实现在这里会去找不存在的次小值，访问 tree[-1]（UB）。
    if (active == 1) {
        tree_node &root = tree[parent];
        root.flag = true;
        root.cnt = tree[only_leaf].cnt;
        root.left_child = only_leaf;
        root.right_child = -1;
        return true;
    }

    while (active > 1) {
        int min1 = find_min();
        if (min1 < 0)
            return false;
        tree[min1].flag = false;

        int min2 = find_min();
        if (min2 < 0)
            return false;
        tree[min2].flag = false;

        tree_node &node = tree[parent];
        node.flag = true;
        node.cnt = tree[min1].cnt + tree[min2].cnt;
        node.left_child = min1;
        node.right_child = min2;

        --parent;
        --active;
    }

    ++parent; // 指向根节点
    return true;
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
        if ((value & 0xFF000000u) != 0) // 高 8 位应为 0
            return false;
        if ((value & 0x800000u) == 0) {
            if (value != 0) // 未使用的表项必须是 0
                return false;
            continue;
        }
        // 深度上限 16，只会用到 bit4..bit19，bit20..22 必须为 0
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

    // 堆式索引在深度 d 的第 d 层最大下标是 2^(d+1)-1。
    // 动态分配，避免旧实现固定 24576 个节点导致的越界。
    std::size_t node_count = static_cast<std::size_t>(1) << (max_depth + 1);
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

            bool one = (entry.bits & (0x10u << j)) != 0;
            pos = pos * 2 + (one ? 1u : 0u);
        }

        if (pos >= tree.size())
            return false;
        if (state[pos] != 0)
            return false;
        state[pos] = 2;

        tree_node &node = tree[pos];
        node.flag = true;
        node.data = static_cast<unsigned char>(entry.symbol);
        node.left_child = -1;
        node.right_child = -1;
    }

    parent = 1;
    return true;
}
