#include "huffman.h"

namespace {

// 返回最后一个路径分隔符之后的位置。
std::size_t basename_start(const std::string &path)
{
    std::size_t slash = path.find_last_of("/\\");
    return (slash == std::string::npos) ? 0 : slash + 1;
}

// 返回最后一个有效扩展名中 '.' 的位置；无扩展名返回 npos。
// 隐藏文件（.bashrc）和结尾的点（file.）不算扩展名。
std::size_t extension_dot(const std::string &path)
{
    std::size_t base = basename_start(path);
    std::size_t dot = path.find_last_of('.');
    if (dot == std::string::npos || dot < base)
        return std::string::npos;
    if (dot == base || dot + 1 == path.size())
        return std::string::npos;
    return dot;
}

} // namespace

namespace huffman {

const char *status_message(Status status) noexcept
{
    switch (status) {
    case Status::Ok:
        return "success";
    case Status::InvalidArgument:
        return "invalid argument";
    case Status::OpenInputFailed:
        return "cannot open input file";
    case Status::OpenOutputFailed:
        return "cannot open output file";
    case Status::EmptyInput:
        return "input file is empty";
    case Status::ReadFailed:
        return "read failed";
    case Status::WriteFailed:
        return "write failed";
    case Status::InvalidFormat:
        return "invalid or unsupported archive format";
    case Status::CorruptedData:
        return "corrupted compressed data";
    case Status::DepthLimitExceeded:
        return "data distribution is too skewed (Huffman code depth exceeds 16)";
    }
    return "unknown error";
}

std::string make_archive_path(const std::string &input_path)
{
    if (input_path.empty())
        return input_path;

    std::size_t dot = extension_dot(input_path);
    if (dot == std::string::npos)
        return input_path + ".rjf";
    return input_path.substr(0, dot) + ".rjf";
}

std::string make_extract_path(const std::string &archive_path, const std::string &file_type)
{
    if (archive_path.empty())
        return archive_path;

    std::size_t dot = extension_dot(archive_path);
    std::string base = (dot == std::string::npos) ? archive_path : archive_path.substr(0, dot);

    if (!file_type.empty())
        return base + "." + file_type;
    if (dot != std::string::npos)
        return base;
    // 归档本身没有扩展名且未保存类型：追加 .out，避免覆盖归档文件
    return archive_path + ".out";
}

} // namespace huffman
