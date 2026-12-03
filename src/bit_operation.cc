#include "head.h"
#include "bit_operation.h"

// 编码格式（与旧实现保持一致）：
//   - bit23（0x800000）是有效标志；第一次 push 时清掉，叶子处再置回；
//   - bit4 起是编码位，低位先写；
//   - 低 4 位是 "深度 - 1"：第一次插入后为 0，表示已有 1 位。
int push_bit(int x, bool bit) // true 为 1，false 为 0
{
    if ((x & 0x800000) == 0x800000) { // 第一次插入
        if (bit)
            x = 0x0010;
        else
            x = 0x0000;
    } else {
        int top = x & 0x000F;
        ++top;
        if (bit)
            x = x | (0x0001 << (top + 4));
        x = (x & 0xFFFFFFF0) | top;
    }
    return x;
}

void get_code(unsigned char &data, unsigned int &sd, int code, unsigned int &sc)
{
    unsigned int len = static_cast<unsigned int>(code) & 0x0F;
    unsigned int mask = 0x1u << (4 + sc);
    for (; sc <= len && sd <= 7; ++sc, ++sd) {
        if ((static_cast<unsigned int>(code) & mask) == mask)
            data = static_cast<unsigned char>(data | (0x1u << sd));
        mask <<= 1;
    }

    if (sd > 7) // 当前输出字节已写满
        sd = 0;
    if (sc > len) // 当前编码已全部写入
        sc = 0;
}

void put_u32_le(unsigned char out[4], std::uint32_t value)
{
    out[0] = static_cast<unsigned char>(value & 0xFFu);
    out[1] = static_cast<unsigned char>((value >> 8) & 0xFFu);
    out[2] = static_cast<unsigned char>((value >> 16) & 0xFFu);
    out[3] = static_cast<unsigned char>((value >> 24) & 0xFFu);
}

std::uint32_t get_u32_le(const unsigned char in[4])
{
    return static_cast<std::uint32_t>(in[0]) |
           (static_cast<std::uint32_t>(in[1]) << 8) |
           (static_cast<std::uint32_t>(in[2]) << 16) |
           (static_cast<std::uint32_t>(in[3]) << 24);
}
