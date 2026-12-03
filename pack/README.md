# huffman_compress 库打包说明（pm 包）

## 打包

```bash
./pack.sh        # 编译 debug/release 两套 libhuffman_compress.a，打包并发布到本地仓库
./pack.sh -f     # 同名同版本已存在时强制覆盖（本地迭代用）
```

产物：

- `~/.project_manager/repo/huffman_compress-0.4.0.pm`
- `~/.project_manager/repo/huffman_compress-0.4.0.pm.sha256`

包内结构：

```text
huffman_compress/
├── manifest.json                        # name/version/lib_type=static/link_libs=["huffman_compress"]
├── include/                             # huffman.h + 可选 huffman_byte_buffer.h
│                                        # 安装到 extern_inc/huffman_compress/
└── lib/
    ├── debug/libhuffman_compress.a      # -g -O0
    └── release/libhuffman_compress.a    # -O3 -mtune=generic
```

库内部实现为自包含的 LZ77 + canonical Huffman；不链接 zlib/zstd 等外部压缩库。

`huffman_byte_buffer.h` 是可选的 `basic::ByteBuffer` 适配头，使用它时需要额外安装
`pm pkg install basic`；核心 `huffman.h` 不依赖 basic。

## 其它项目依赖 huffman_compress

```bash
pm init MyApp .
pm pkg install huffman_compress -p MyApp
# 或
pm deps add huffman_compress -p MyApp
```

安装后会自动完成（无需手工配置）：

- 头文件 → `MyApp/extern_inc/huffman_compress/huffman.h`
- 库文件 → `MyApp/lib/{debug,release}/libhuffman_compress.a`
- 配置写入：
  - `dependencies`：`huffman_compress@0.4.0`
  - `deps.libs`：`["huffman_compress"]`

## 代码里怎么引用

```cpp
#include <huffman_compress/huffman.h>

huffman::Status st = huffman::compress_file("in.txt", "in.rjf");
```

新归档为 v2 格式；库仍能解压旧 v1 `.rjf`。

同时支持文件 API 与 `compress_buffer` / `extract_buffer` 内存 API。

二进制格式细节见 [../doc/format-v2.md](../doc/format-v2.md)。

## 升级版本

1. 修改 `pack/manifest.json` 与 `pack/pack.sh` 中的 `PKG_VERSION`（保持一致）；
2. 执行 `./pack.sh`；
3. 使用方执行 `pm pkg install huffman_compress@<新版> -p MyApp`
   （旧版本残留会自动清理）。
