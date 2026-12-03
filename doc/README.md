# 文档索引

| 文档 | 内容 |
|---|---|
| [format-v2.md](format-v2.md) | `.rjf` v2 二进制格式：文件头、块模式、canonical Huffman、LZ77、CRC |
| [implementation.md](implementation.md) | 代码结构与调用链：v2 编解码、内存 API、v1 兼容读取、构建/测试/打包 |

新归档默认写 v2；旧 v1 `.rjf` 仍可解压。v1 的写路径已移除，只保留 v1 读取器。
