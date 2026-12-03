#include "head.h"
#include "build_tree.h"
#include "decode.h"

Decode::Decode(BuildTree &btpara, RWFile &rwfpara)
    : node_pos(1), bt(btpara), rwf(rwfpara)
{
}

huffman::Status Decode::decode(unsigned char code, bool is_end, unsigned int len)
{
    if (len > 8 || bt.tree.size() < 2)
        return huffman::Status::InvalidFormat;

    for (unsigned int i = 0; i < len; ++i) {
        if (node_pos >= bt.tree.size())
            return huffman::Status::CorruptedData;

        bool one = (code & (1u << i)) != 0;
        node_pos = node_pos * 2 + (one ? 1u : 0u);

        if (node_pos >= bt.tree.size())
            return huffman::Status::CorruptedData;

        if (bt.tree[node_pos].flag) {
            if (!rwf.write_byte(bt.tree[node_pos].data))
                return huffman::Status::WriteFailed;
            node_pos = 1;
        }
    }

    if (is_end) {
        // 最后一个标记位必须刚好结束在一个叶节点上
        if (node_pos != 1)
            return huffman::Status::CorruptedData;
        if (!rwf.flush())
            return huffman::Status::WriteFailed;
    }
    return huffman::Status::Ok;
}
