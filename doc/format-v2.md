# .rjf v2 格式说明

本文描述 `huffman_compress` 0.2 及以后写出的 v2 归档格式。所有多字节整数均为**小端**。
文件 API 与内存 `compress_buffer` 写出的归档格式完全相同。

## 1. 文件结构

```text
Header:
  0   4B  magic = "HUF2"
  4   1B  version = 2
  5   1B  flags = 0
  6   8B  original_size（原始文件字节数）
  14  1B  type_len（0..20）
  15  nB  type（原文件扩展名，可为空）

Blocks:
  重复若干块，直到累计解压字节数 == original_size

Footer:
  4B  CRC32（对完整原始数据计算，多项式 0xEDB88320）
```

- `type_len` 最大 20；读取时拒绝控制字符、`/`、`\` 等不安全字符。
- 空文件不支持压缩，`compress_file` 返回 `EmptyInput`。
- v1 归档第一个字节是 `type_len`（≤20），因此不会与 `HUF2`（首字节 0x48）混淆。

## 2. 块结构

```text
raw_len   4B  该块解压后的字节数（1..1,048,576）
comp_len  4B  payload 字节数（不含码长表）
mode      1B  块模式
[码长表]       仅 Huffman / LZ 模式存在
payload   comp_len 字节
```

块模式：

| mode | 名称 | 说明 |
|---:|---|---|
| 0 | stored | 原样保存；`comp_len == raw_len` |
| 1 | RLE | 行程编码，见第 3 节 |
| 2 | Huffman | 256 符号 canonical Huffman |
| 3 | LZ | LZ77 token + 512 符号 litlen Huffman + 17 符号距离 Huffman |

编码器对每块依次尝试 stored / RLE / Huffman / LZ，选择 `码长表 + payload` 最小的模式；
平局保留先尝试的 stored。每块最大 1MB。

## 3. RLE 模式

payload 是若干 `[byte][varint count]` 对：

- `byte`：被重复的字节；
- `count`：重复次数（≥1），按 7 bit 一组、低位先写，最高位表示继续；
- 所有 count 之和必须等于 `raw_len`。

例如 1MB 全零块只有一个对：`00` + varint(1048576)，共 4–5 字节。

## 4. 码长表编码

Huffman / LZ 块在 payload 前存放码长表。每个表的格式为：

```text
1B encoding
  encoding = 0: 原始码长，紧跟 n 个字节
  encoding = 1: RLE，紧跟 2B pair_count，再跟 pair_count 个 [length][run]
  encoding = 2: bitmap，紧跟 ceil(n/8) 字节 bitmap，再按 symbol 升序写非零码长
```

- bitmap 的 bit `i % 8` 对应 symbol `i`；为 1 表示该符号有码长；
- RLE 的 `run` 为 1..255；长 run 拆成多个 pair；
- 编码器选择三种表示中最小的一种；
- v2 不使用 v1 的 32-bit 编码表，也没有 `0x800000` 有效标志。

各模式的表大小：

| 模式 | 码长表 |
|---|---|
| Huffman | 256 个码长 |
| LZ | 512 个 litlen 码长 + 17 个距离码长 |

## 5. Canonical Huffman 与位序

- 码长必须 ≤32 bit；由码长按 canonical 规则生成 MSB-first code；
- 写入位流前把 code 反转成 LSB-first；
- 位流本身 **LSB-first**：第一个 bit 是第一个字节的 bit0；
- 解码使用 12-bit 快表：`(symbol << 4) | length`；未命中则走 canonical 慢路径，
  因此支持长度 >12 的深码；
- 每个块的 payload 末尾允许有不超过 7 bit 的 padding，解码按 `raw_len` 停止。

## 6. LZ 模式 token

LZ 块先对块内数据做 LZ77：

- 窗口 65,535 字节，最小匹配 3，最大匹配 258；
- 匹配不跨块；允许重叠复制（distance < length）；
- hash chain 长度上限 64，带 lazy matching（下一位置匹配更长时改为输出字面量）。

litlen 符号：

| 符号 | 含义 |
|---|---|
| 0..255 | 字面量字节 |
| 256..511 | 匹配长度 = symbol - 256 + 3（3..258） |

距离编码为 17 个分档 + 额外 bit：

| code | 距离范围 | base | extra bits |
|---:|---|---:|---:|
| 0 | 1 | 1 | 0 |
| 1 | 2 | 2 | 0 |
| 2 | 3..4 | 3 | 1 |
| 3 | 5..8 | 5 | 2 |
| c (≥2) | base .. base+2^(c-1)-1 | 2^(c-1)+1 | c-1 |
| 16 | 32769..65535 | 32769 | 15 |

编码顺序：litlen Huffman code；若为长度符号，再写距离 Huffman code，最后写距离额外 bit（LSB-first）。

## 7. 校验与容错

- `CRC32` 使用多项式 `0xEDB88320`，覆盖完整原始数据；
- 解码后 CRC 不一致返回 `CorruptedData`；
- 块循环必须恰好累计到 `original_size`；块结束后文件位置必须正好剩 4B CRC；
- `raw_len` ≤1MB，`comp_len` ≤4MB+4096，码长 ≤32，所有距离/长度在复制前校验；
- 压缩/解压均写临时文件，成功后 `rename`；失败不留下半成品，也不破坏已有输出。

## 8. v1 兼容

v1 格式：

```text
| 1B 类型长度 n | nB 类型 | 1024B 编码表（256 × int32 小端） | 位流 | 1B 尾部标记 |
```

- 编码表项：bit23 有效标志、bit0..3 存深度减一、bit4 起存编码位；
- 尾部标记 `1..7` 表示最后一个数据字节的有效位数，`8` 表示 8 位全部有效；
- v1 码深上限 16；
- **v2 解码器仍能读取 v1**；v1 写路径已移除；
- 0.1.x 旧二进制不能读取 v2 归档。
