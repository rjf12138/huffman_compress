#include <string>
#include <vector>

#include "file_util.h"
#include "huffman.h"
#include "rwfile.h"
#include "v2_compress.h"

namespace {

// 取路径最后一个扩展名；隐藏文件（.bashrc）和结尾的点不算扩展名。
std::string file_extension(const std::string &path)
{
    const std::size_t slash = path.find_last_of("/\\");
    const std::size_t base = (slash == std::string::npos) ? 0 : slash + 1;
    const std::size_t dot = path.find_last_of('.');
    if (dot == std::string::npos || dot < base)
        return "";
    if (dot == base || dot + 1 == path.size())
        return "";
    return path.substr(dot + 1);
}

} // namespace

namespace huffman {

Status compress_file(const std::string &input_path, const std::string &output_path)
{
    if (input_path.empty() || output_path.empty())
        return Status::InvalidArgument;

    RWFile rwf;
    if (!rwf.open_read_only(input_path.c_str()))
        return Status::OpenInputFailed;

    unsigned long long size = 0;
    if (!rwf.file_length(size))
        return Status::ReadFailed;
    if (size == 0)
        return Status::EmptyInput;

    std::string file_type = file_extension(input_path);
    if (file_type.size() > kMaxFileTypeLength)
        file_type.resize(kMaxFileTypeLength);

    internal::TempOutput temp(output_path);
    Status status = v2::write_archive(rwf, size, file_type, temp.path());
    if (status != Status::Ok) {
        rwf.close_write();
        return status;
    }
    if (!temp.commit())
        return Status::WriteFailed;
    return Status::Ok;
}

Status compress_buffer(const unsigned char *input, std::size_t input_size,
                       std::string &archive, const std::string &file_type)
{
    if (input == nullptr && input_size != 0)
        return Status::InvalidArgument;
    if (input_size == 0)
        return Status::EmptyInput;

    std::string type = file_type;
    if (type.size() > kMaxFileTypeLength)
        type.resize(kMaxFileTypeLength);

    std::vector<unsigned char> output;
    RWFile rwf;
    if (!rwf.open_memory_read(input, input_size))
        return Status::ReadFailed;
    if (!rwf.open_memory_write(output))
        return Status::WriteFailed;

    Status status = v2::write_archive_stream(rwf, input_size, type);
    if (status != Status::Ok)
        return status;
    if (!rwf.close_write())
        return Status::WriteFailed;

    if (output.empty())
        archive.clear();
    else
        archive.assign(reinterpret_cast<const char *>(output.data()), output.size());
    return Status::Ok;
}

Status compress_buffer(const std::string &input, std::string &archive,
                       const std::string &file_type)
{
    return compress_buffer(reinterpret_cast<const unsigned char *>(input.data()),
                           input.size(), archive, file_type);
}

Status compress_buffer(const std::vector<unsigned char> &input,
                       std::vector<unsigned char> &archive,
                       const std::string &file_type)
{
    std::string archive_bytes;
    Status status = compress_buffer(input.empty() ? nullptr : input.data(),
                                    input.size(), archive_bytes, file_type);
    if (status != Status::Ok)
        return status;
    archive.assign(archive_bytes.begin(), archive_bytes.end());
    return Status::Ok;
}

} // namespace huffman
