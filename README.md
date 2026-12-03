# huffman_compress

自包含的 C++ 压缩库：**LZ77 + canonical Huffman**，不依赖 zlib/zstd 等外部压缩库，
只使用项目自身代码（gtest 仅用于测试，由 pm 管理）。
项目由 [pm](../project_manager) 管理，构建产物为静态库 `libhuffman_compress.a`，
也可打包成 `.pm` 供其它项目安装。

- 新写归档使用 **v2 格式**（magic/CRC/块模式）；
- **旧 v1 `.rjf` 归档仍可解压**；v1 的写路径已移除，仅保留读取器；
- v2 归档不能被 0.1.x 的旧二进制读取；
- 同时提供**文件 API**和**内存 buffer API**（`std::string` 字节缓冲/原始指针）。

## 目录

```
huffman_compress/
├── .pmconfig/config.json   # pm 项目配置
├── inc/huffman.h           # 对外公共头文件
├── src/                    # 库实现与内部头文件
├── main/
│   ├── main.cc             # 命令行工具
│   └── huffman_test.cc     # gtest 用例
├── pack/                   # .pm 打包脚本与 manifest
├── doc/                    # v2 格式/实现文档
└── README.md
```

## 构建与运行

```bash
pm load /home/ruanjian/workspace/project/huffman_compress
pm pkg install gtest -p huffman_compress   # 仅测试目标需要
pm build huffman_compress -r

pm run huffman_compress -- -h
pm run huffman_compress -- -c input.txt    # 生成 input.rjf（v2）
pm run huffman_compress -- -e input.rjf    # 还原 input.txt
```

产物：

- `output/debug/lib/libhuffman_compressd.a`（debug 带 `d` 后缀）
- `output/debug/bin/huffman_compress_cli`
- `output/debug/bin/huffman_test`

测试：

```bash
./output/debug/bin/huffman_test
```

## 作为库使用

### 方式一：本地打包 + pm 安装

```bash
cd pack && ./pack.sh          # 发布到 ~/.project_manager/repo/huffman_compress-0.4.0.pm
pm init MyApp .
pm pkg install huffman_compress -p MyApp
```

```cpp
#include <huffman_compress/huffman.h>

int main()
{
    huffman::Status st = huffman::compress_file("a.txt", "a.rjf");
    if (st != huffman::Status::Ok)
        return 1;

    huffman::ArchiveInfo info;
    st = huffman::inspect_archive("a.rjf", info);
    if (st != huffman::Status::Ok)
        return 1;

    return huffman::extract_file("a.rjf", "a.restored.txt") == huffman::Status::Ok ? 0 : 1;
}
```

### 内存数据

```cpp
#include <huffman_compress/huffman.h>
#include <string>

std::string raw = "in-memory payload";
std::string archive;
std::string restored;

huffman::Status st = huffman::compress_buffer(raw, archive, "txt");
if (st == huffman::Status::Ok)
    st = huffman::extract_buffer(archive, restored);
```

- `std::string` **是二进制安全的**：按 `data()+size()` 处理，可包含 NUL；
- 推荐显式使用 `std::vector<unsigned char>` 重载：

```cpp
std::vector<unsigned char> raw(input.begin(), input.end());
std::vector<unsigned char> archive, restored;
huffman::compress_buffer(raw, archive, "bin");
huffman::extract_buffer(archive, restored);
```

- 也有 `const unsigned char* + size` 重载；
- 内存归档与文件 API 完全互通；
- `extract_buffer` 同时支持 v2 与旧 v1 归档；
- 失败时输出参数保持不变。

### 可选：basic::ByteBuffer 适配

如果项目已经在使用 pm 包 `basic` 的 `basic::ByteBuffer`，可额外包含适配头：

```bash
pm pkg install basic -p MyApp
```

```cpp
#include <huffman_compress/huffman_byte_buffer.h>

basic::ByteBuffer raw, archive, restored;
raw.write_bytes(input.data(), static_cast<ssize_t>(input.size()));
huffman::compress_buffer(raw, archive, "txt");
huffman::extract_buffer(archive, restored);
```

- 适配层使用 `data_size()` + `read_only()` 按字节复制，二进制安全；
- **不要用 `ByteBuffer::str()` 取二进制**：它按 C 字符串构造，遇到 NUL 会截断；
- ByteBuffer 是 1GB 上限的环形缓冲；核心库不依赖 basic，只有使用该适配头时才需要安装 basic。

### 方式二：直接链接本项目的静态库

```bash
g++ -std=c++14 -Iinc main.cc -Loutput/debug/lib -lhuffman_compressd
```

## 公共 API

| 接口 | 说明 |
|---|---|
| `compress_file(input, output)` | 压缩文件；先写临时文件，成功后原子替换输出 |
| `extract_file(archive, output)` | 解压到指定路径；失败时原输出文件保持不变 |
| `compress_buffer(input, archive, type)` | 内存压缩；支持 `std::string` / `std::vector<unsigned char>` / 指针；`type` 可选（≤20B） |
| `extract_buffer(archive, output)` | 内存解压；支持 v1/v2；同上三种输入输出类型 |
| `inspect_archive(archive, info)` | 只读归档头；返回类型、格式版本、原始大小等 |
| `make_archive_path(input)` | 由原文件名推导 `.rjf` 文件名 |
| `make_extract_path(archive, type)` | 由归档名和类型推导解压文件名 |
| `status_message(status)` | 状态码转可读字符串 |

`ArchiveInfo`：`file_type`、`payload_size`、`format_version`（1/2）、`original_size`。

所有接口通过 `huffman::Status` 返回结果，不抛异常、不调用 `exit()`，可用于长驻进程。

## 文档

| 文档 | 内容 |
|---|---|
| [doc/format-v2.md](doc/format-v2.md) | v2 二进制格式：文件头、块模式、码长表、LZ77、CRC |
| [doc/implementation.md](doc/implementation.md) | 代码模块、压缩/解压调用链、内存 API、v1 兼容与调参 |

## 归档格式（v2）

```
| "HUF2" | version | flags | original_size(8) | type_len | type |
| block: raw_len(4) | comp_len(4) | mode(1) | [码长表] | payload | ... |
| CRC32(4) |
```

- 块模式：`0=stored`、`1=RLE`、`2=Huffman`、`3=LZ77+Huffman`；每块自动选择最小结果；
- 块原始大小 1MB；LZ77 窗口 64KB（块内）；
- 码长表使用 raw/RLE/bitmap 三种编码中最小的一种；
- 编码位 LSB-first，canonical Huffman 支持深码（最多 32 bit）；
- CRC32 校验原始数据，解码失败不会留下半成品输出。

旧 v1 格式（`|类型长度|类型|1024B 编码表|位流|尾部标记|`）仍由解码器识别并解压。

## 实测压缩率（8.4MB 语料，-O2，暖缓存）

| 语料 | v2 压缩率 | gzip -6 | zstd-3 |
|---|---:|---:|---:|
| 自然文档 vimdoc | **3.42×** | 3.34× | 3.36× |
| 混合头文件 text_ascii | **6.47×** | 6.17× | 6.26× |
| 二进制 | **2.87×** | 2.95× | 3.01× |
| 随机数据 | 1.00×（stored） | 1.00× | — |
| 8MB 单字符 | **~66576×** | ~1028× | — |
| 5KB 源码 | **2.62×** | 2.91× | — |

压缩速度约 13–64 MB/s，解压约 119–271 MB/s（数据相关）；
对重复数据匹配越多，速度反而更高。以上是单机 release 数据，仅作方向参考。

## 限制

- 不支持空文件（返回 `EmptyInput`）；
- LZ77 只引用当前块内历史，不跨块匹配；
- 单个 Huffman 码最长 32 bit；极端分布块会回退到 RLE/stored；
- 随机/不可压数据走 stored，归档只多出文件头/块头/CRC（每 1MB 块约 9B）；
- 小文件仍受每块码长表开销影响，5KB 文本约 2.6×，大文件接近/超过 gzip。

## 打包

详见 [pack/README.md](pack/README.md)。
