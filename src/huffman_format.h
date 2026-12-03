#ifndef HUFFMAN_FORMAT_H
#define HUFFMAN_FORMAT_H

#include <cstddef>

#include "huffman.h"

namespace huffman {
namespace format {

// 256 项编码表，每项按 4 字节小端写入。
constexpr std::size_t kCodeTableBytes = kAlphabetSize * 4;

// 归档最后一个字节是尾部标记：
//   1..7 表示倒数第二个字节只有低 N 位有效；
//   8    表示倒数第二个字节 8 位全部有效。
constexpr unsigned int kAlignedTail = 8;
constexpr unsigned int kMaxTailBits = 8;

} // namespace format
} // namespace huffman

#endif
