# huffman_compress

C++ Huffman 文件压缩库，附带一个命令行工具。项目由 [pm](../project_manager)
管理，构建产物为静态库 `libhuffman_compress.a`，也可打包成 `.pm` 供其它项目安装使用。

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
└── README.md
```

## 构建与运行

```bash
pm load /home/ruanjian/workspace/project/huffman_compress
pm pkg install gtest -p huffman_compress   # 仅测试目标需要
pm build huffman_compress -r

pm run huffman_compress -- -h
pm run huffman_compress -- -c input.txt    # 生成 input.rjf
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
cd pack && ./pack.sh          # 发布到 ~/.project_manager/repo/huffman_compress-0.1.0.pm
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

### 方式二：直接链接本项目的静态库

```bash
g++ -std=c++14 -Iinc main.cc -Loutput/debug/lib -lhuffman_compressd
```

## 公共 API

| 接口 | 说明 |
|---|---|
| `compress_file(input, output)` | 压缩文件；先写临时文件，成功后原子替换输出 |
| `extract_file(archive, output)` | 解压到指定路径；失败时原输出文件保持不变 |
| `inspect_archive(archive, info)` | 只读归档头，取得原文件类型与位流大小 |
| `make_archive_path(input)` | 由原文件名推导 `.rjf` 文件名 |
| `make_extract_path(archive, type)` | 由归档名和类型推导解压文件名 |
| `status_message(status)` | 状态码转可读字符串 |

所有接口通过 `huffman::Status` 返回结果，不抛异常、不调用 `exit()`，可用于长驻进程。

## 归档格式

与旧版 `.rjf` 格式保持兼容：

```
| 1B 类型长度 n | n B 扩展名 | 1024B 编码表（256 × int32 小端） | 位流 | 1B 尾部标记 |
```

- 编码位低位先写（LSB-first）；
- 尾部标记 `1..7`：倒数第二个字节只有低 N 位有效；`8`：最后一字节 8 位全部有效；
- 编码表项：`bit23` 有效标志、`bit0..3` 存深度减一、`bit4` 起存编码位。

## 限制

- Huffman 码最大深度 16；频率分布过于极端（如斐波那契频率）时压缩会返回
  `DepthLimitExceeded`，而不是生成损坏的归档。
- 不支持空文件（返回 `EmptyInput`）。
- 固定 1KB 编码表，小文件或随机数据会略微膨胀。
- 归档没有 CRC/魔数校验：损坏的归档会被拒绝或报 `CorruptedData`，但无法修复。

## 打包

详见 [pack/README.md](pack/README.md)。
