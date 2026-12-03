# 实现说明

## 1. 模块划分

| 文件 | 职责 |
|---|---|
| `inc/huffman.h` | 核心对外头文件：Status、文件/内存 compress/extract/inspect、路径辅助 |
| `inc/huffman_byte_buffer.h` | 可选适配层：`basic::ByteBuffer` 与内存 API 互转；仅使用该头时需要 pm 包 basic |
| `src/compress.cc` | 公共 `compress_file` / `compress_buffer` 入口 |
| `src/v2_common.h/.cc` | v2 常量、距离分档表、CRC32 |
| `src/v2_codec.h/.cc` | BitWriter/BitReader、canonical Huffman 构建器 `HuffmanCode`、12-bit 快表 `HuffmanDecoder`、码长表序列化 |
| `src/v2_lz.h/.cc` | 块内 LZ77：hash chain、lazy matching、距离分档 |
| `src/v2_compress.h/.cc` | `v2::write_archive`：读 1MB 块、选择模式、写块与 CRC |
| `src/v2_extract.h/.cc` | v2 头部/块解码 + v1/v2 格式分派（公共 `inspect_archive`/`extract_file`/`extract_buffer`） |
| `src/extract.cc` | **仅 v1 兼容读取**：旧头解析、`BuildTree::rebuild`、`Decode` |
| `src/build_tree.h/.cc` | v1 解码树重建（v2 不使用） |
| `src/decode.h/.cc` | v1 逐位树解码（v2 不使用） |
| `src/rwfile.h/.cc` | 文件 + 内存双模式 I/O（v1 解码与 v2 共用） |
| `src/huffman.cc` | 状态字符串、`.rjf` 文件名辅助 |
| `src/file_util.h` | 临时输出 `TempOutput`（写临时文件 + rename） |
| `main/main.cc` | CLI：`-c/-e/-h` |
| `main/huffman_test.cc` | gtest 用例（20 项） |

## 2. 压缩调用链

```text
huffman::compress_file                 (src/compress.cc)
  ├─ RWFile::open_read_only / file_length / 空文件检查
  ├─ file_extension(input)             // 最长 20B
  ├─ TempOutput(output)                // 原子输出
  └─ v2::write_archive                 (src/v2_compress.cc)
       ├─ 写 HUF2 文件头
       ├─ 循环读 1MB 块
       │    ├─ Crc32::update
       │    └─ encode_block
       │         ├─ encode_stored      // 原样
       │         ├─ encode_rle         // [byte][varint count]
       │         ├─ encode_huffman     // HuffmanCode + BitWriter
       │         └─ encode_lz          // lz_tokenize + 两套 HuffmanCode + BitWriter
       ├─ 选择 码长表 + payload 最小的块模式
       ├─ 写块头（raw_len/comp_len/mode）+ 表 + payload
       ├─ 写 CRC32 footer
       └─ close_write
  └─ TempOutput::commit                // rename 替换目标
```

模式选择是逐块进行的；同一文件的不同块可以使用不同模式。

## 3. 解压调用链

```text
huffman::inspect_archive / extract_file     (src/v2_extract.cc)
  ├─ 读前 4 字节
  ├─ 等于 "HUF2" → v2::extract_archive_after_magic
  │    ├─ 读文件头（version/flags/original_size/type）
  │    ├─ 循环读块头（raw_len/comp_len/mode）
  │    │    ├─ stored   → 直接读取 raw_len 字节
  │    │    ├─ RLE      → decode_rle
  │    │    ├─ Huffman  → read_lengths(256) + HuffmanDecoder + BitReader
  │    │    └─ LZ       → read_lengths(512)+read_lengths(17)
  │    │                   + decode_lz（litlen/距离码 + 额外 bit + 重叠复制）
  │    ├─ 校验累计解压大小 == original_size
  │    ├─ 读 footer CRC32 并比对
  │    └─ close_write + TempOutput::commit
  └─ 非 HUF2 → internal::extract_v1          (src/extract.cc)
       ├─ read_archive_header（1KB int 编码表）
       ├─ BuildTree::rebuild（最大深度 ≤16）
       ├─ Decode::decode（逐位走树、尾部标记）
       └─ 临时文件 + commit
```

## 4. 内存 API 调用链

内存 API 不经过临时文件，复用同一套块编解码：

```text
huffman::compress_buffer(raw, archive)
  ├─ RWFile::open_memory_read(raw.data(), raw.size())
  ├─ RWFile::open_memory_write(archive_vector)
  └─ v2::write_archive_stream           // 与文件压缩共用
       ├─ 1MB 块编码（stored/RLE/Huffman/LZ）
       └─ 写 v2 头 + 块 + CRC32

huffman::extract_buffer(archive, output)
  ├─ RWFile::open_memory_read(archive.data(), archive.size())
  ├─ RWFile::open_memory_write(output_vector)
  ├─ 读 magic
  │    ├─ HUF2 → v2::extract_archive_after_magic_stream
  │    └─ 否则 → internal::extract_v1_stream
  └─ 成功后才把 output_vector 赋给 output
```

- 文件 API 只是把 `RWFile` 换成文件/临时文件，再调用同一组 `*_stream` 函数；
- 内存 API 支持 `std::string`、`std::vector<unsigned char>`、`const unsigned char * + size`；
- `std::string` 按 `data()+size()` 处理，二进制安全（可含 NUL）；
- `extract_buffer` 同时支持 v2 与旧 v1 归档；
- 失败时输出参数保持不变（内部先写临时 vector）。

### basic::ByteBuffer 适配（可选）

`inc/huffman_byte_buffer.h` 提供 inline 重载：

```cpp
huffman::compress_buffer(basic::ByteBuffer &input, basic::ByteBuffer &archive, type);
huffman::extract_buffer(basic::ByteBuffer &archive, basic::ByteBuffer &output);
```

- 使用 `data_size()` + `read_only()` 复制，避免 `ByteBuffer::str()` 在 NUL 处截断；
- 需要安装 pm 包 `basic`，核心库/头文件本身不依赖 basic；
- ByteBuffer 是 1GB 上限的环形缓冲。

## 5. v2 关键参数

| 参数 | 值 | 位置 |
|---|---:|---|
| 块大小 | 1MB | `v2_common.h` `kBlockSize` |
| LZ 窗口 | 65,535B | `kWindowSize` |
| 最小/最大匹配 | 3 / 258 | `kMinMatch` / `kMaxMatch` |
| hash chain | 64 + lazy | `v2_lz.cc` |
| Huffman 码长上限 | 32 bit | `kMaxCodeBits` |
| 解码快表 | 12 bit | `HuffmanDecoder::kFastBits` |
| 距离分档 | 17 档 | `kDistanceBase` / `kDistanceExtraBits` |
| 块模式 | stored/RLE/Huffman/LZ | `BlockMode` |

调参影响：

- 块越大 → 块头/码长表开销越小、重复数据匹配更多，但内存/延迟增加、
  非平稳数据可能不如小块；
- chain 越大 / lazy → 压缩率更高、编码更慢；
- 12-bit 快表 → 大多数普通码一次查表；超过 12 bit 的码走慢路径。

## 6. v1 代码的去留

已删除（公共 API 不再使用）：

- `src/compress.h`（旧 `Compress` 类）
- `src/encode.h/.cc`（旧 `Encode` 树遍历）
- `src/bit_operation.h/.cc`（`push_bit`/`get_code`/旧编码表序列化）
- `src/huffman_format.h`（旧压缩端常量）
- `BuildTree` 的压缩树构造/build/find_min/root，`tree_node` 的 cnt/children 字段

保留（旧归档解压需要）：

- `src/extract.cc` 的 `inspect_v1`/`extract_v1`
- `BuildTree::rebuild`
- `Decode::decode`
- v1 头解析与尾部标记校验

公共 API 保持：`compress_file`、`extract_file`、`inspect_archive`、
`make_archive_path`、`make_extract_path`、`status_message`。
`ArchiveInfo` 新增 `format_version` / `original_size`（v1 分别返回 1 / 0）。

## 7. 错误与原子性

- 所有 I/O 返回值都会检查，库接口不抛异常、不调用 `exit()`；
- 压缩/解压写 `<output>.tmp.<pid>.<seq>`，成功才 rename；
- 解码失败返回 `InvalidFormat` / `CorruptedData`，原输出文件保持不变；
- CRC 覆盖原始数据，能检测 payload、码长表或尾部损坏（只要未导致解码提前失败）。

## 8. 构建、测试、打包

```bash
pm load /home/ruanjian/workspace/project/huffman_compress
pm pkg install gtest -p huffman_compress   # 测试依赖
pm build huffman_compress -r
./output/debug/bin/huffman_test

pm build huffman_compress -t release -r
cd pack && ./pack.sh -f                    # 发布 .pm 到本地仓库
```

测试覆盖：

- 文本/全字节/随机/单符号/1-3 字节/1MB 块边界；
- v2 四种块模式（stored/RLE/Huffman/LZ）；
- CRC 损坏、截断、垃圾输入、输出原子性；
- 手工构造 v1 归档并解压；
- 深 Huffman / Fibonacci 频率；
- ASan/UBSan 与随机变异归档模糊测试（人工验证）。
