#ifndef HUFFMAN_COMPRESS_HUFFMAN_H
#define HUFFMAN_COMPRESS_HUFFMAN_H

#include <cstddef>
#include <string>
#include <vector>

namespace huffman {

// 归档格式固定参数：
//   - 字节字母表固定 256 项；
//   - 原文件扩展名最多保存 20 字节；
//   - v1 旧格式码深上限 16（仅解码旧归档时使用）；
//   - v2 使用 canonical Huffman，码长可超过 16。
constexpr std::size_t kAlphabetSize = 256;
constexpr std::size_t kMaxFileTypeLength = 20;
constexpr unsigned int kMaxCodeDepth = 16; // v1 legacy

// 库接口统一用状态码返回结果，不抛异常、不调用 exit()。
enum class Status {
    Ok = 0,                // 成功
    InvalidArgument,       // 路径为空、内部参数非法
    OpenInputFailed,       // 打不开输入文件（不存在、无权限、非普通文件）
    OpenOutputFailed,      // 打不开输出文件（目录不存在、无权限）
    EmptyInput,            // 输入文件为空（本格式不支持空文件）
    ReadFailed,            // 读取失败
    WriteFailed,           // 写入/落盘失败
    InvalidFormat,         // 不是有效的 .rjf 归档，或编码表非法
    CorruptedData,         // 数据位流损坏（越界路径、尾部不完整等）
    DepthLimitExceeded,    // 旧 v1 编码器的深度限制；v2 压缩不再返回此状态
};

const char *status_message(Status status) noexcept;

// 归档头信息（只读头部，不做解压）。
struct ArchiveInfo {
    std::string file_type;                    // 压缩时保存的原文件扩展名，可能为空
    unsigned long long payload_size = 0;      // v1: 位流数据区（含尾部标记）；v2: 块区字节数
    unsigned int format_version = 0;          // 1 或 2
    unsigned long long original_size = 0;     // v2 保存的原始大小；v1 为 0
};

// 读取归档头。失败时 info 不被修改。
Status inspect_archive(const std::string &archive_path, ArchiveInfo &info);

// 将 input_path 压缩为 output_path（.rjf 格式）。
// 先写临时文件，成功后再原子替换 output_path；失败不会留下半成品。
Status compress_file(const std::string &input_path, const std::string &output_path);

// 将 archive_path 解压到 output_path。
// 同样采用临时文件 + rename，失败时 output_path 原有内容保持不变。
Status extract_file(const std::string &archive_path, const std::string &output_path);

// 内存数据压缩：input/input_size 为原始字节，archive 为输出归档。
// file_type 可选（最多 20 字节，仅写入归档元数据）。
// 成功时替换 archive；失败时 archive 保持不变。
Status compress_buffer(const unsigned char *input, std::size_t input_size,
                       std::string &archive,
                       const std::string &file_type = "");
Status compress_buffer(const std::string &input, std::string &archive,
                       const std::string &file_type = "");

// std::vector<unsigned char> 重载：显式的二进制字节容器。
Status compress_buffer(const std::vector<unsigned char> &input,
                       std::vector<unsigned char> &archive,
                       const std::string &file_type = "");

// 内存数据解压：支持 v2 和旧 v1 归档。
// 成功时替换 output；失败时 output 保持不变。
Status extract_buffer(const unsigned char *archive, std::size_t archive_size,
                      std::string &output);
Status extract_buffer(const std::string &archive, std::string &output);
Status extract_buffer(const std::vector<unsigned char> &archive,
                      std::vector<unsigned char> &output);

// 由原文件名推导压缩文件名：替换最后一个扩展名为 .rjf，无扩展名则追加。
std::string make_archive_path(const std::string &input_path);

// 由归档名和归档内保存的扩展名推导解压文件名。
// file_type 为空时去掉归档扩展名；归档没有扩展名时追加 .out 避免覆盖自身。
std::string make_extract_path(const std::string &archive_path, const std::string &file_type);

} // namespace huffman

#endif
