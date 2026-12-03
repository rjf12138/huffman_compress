#ifndef BIT_OPERATION_H
#define BIT_OPERATION_H

#include <cstdint>

// 向 code 中追加一位。编码约定：
//   bit4 起依次存放编码位（低位先写）；
//   低 4 位存放 "已写入位数 - 1"；
//   bit23（0x800000）作为 "有效编码" 标志。
int push_bit(int x, bool bit);

// 把一个编码的最高 len+1 位写入输出字节流。
// data: 正在拼装的输出字节；sd: data 中已写入的位数；
// code: 编码表中的 int；sc: 当前编码已消费的位数。
void get_code(unsigned char &data, unsigned int &sd, int code, unsigned int &sc);

// 编码表按 4 字节小端序列化/反序列化。
void put_u32_le(unsigned char out[4], std::uint32_t value);
std::uint32_t get_u32_le(const unsigned char in[4]);

#endif
