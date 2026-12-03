#include <cstring>
#include <iostream>
#include <string>

#include "huffman.h"

namespace {

void help_info(const char *prog_name)
{
    std::cerr << "Usages:" << std::endl;
    std::cerr << "  " << prog_name << " -c <file>" << std::endl;
    std::cerr << "  " << prog_name << " -e <file.rjf>" << std::endl;
    std::cerr << "  " << prog_name << " -h" << std::endl;
    std::cerr << "OPTIONS:" << std::endl;
    std::cerr << "  -c\tcompress <file> to <file>.rjf" << std::endl;
    std::cerr << "  -e\textract <file.rjf>" << std::endl;
    std::cerr << "  -h\thelp info" << std::endl;
}

int run_compress(const std::string &input)
{
    const std::string output = huffman::make_archive_path(input);
    huffman::Status status = huffman::compress_file(input, output);
    if (status != huffman::Status::Ok) {
        std::cerr << "compress " << input << " failed: "
                  << huffman::status_message(status) << std::endl;
        return 1;
    }
    return 0;
}

int run_extract(const std::string &archive)
{
    huffman::ArchiveInfo info;
    huffman::Status status = huffman::inspect_archive(archive, info);
    if (status != huffman::Status::Ok) {
        std::cerr << "inspect " << archive << " failed: "
                  << huffman::status_message(status) << std::endl;
        return 1;
    }

    const std::string output = huffman::make_extract_path(archive, info.file_type);
    status = huffman::extract_file(archive, output);
    if (status != huffman::Status::Ok) {
        std::cerr << "extract " << archive << " failed: "
                  << huffman::status_message(status) << std::endl;
        return 1;
    }
    return 0;
}

} // namespace

int main(int argc, char **argv)
{
    if (argc < 2) {
        help_info(argv[0]);
        return 1;
    }

    if (std::strcmp(argv[1], "-h") == 0) {
        help_info(argv[0]);
        return 0;
    }

    if (std::strcmp(argv[1], "-c") == 0 || std::strcmp(argv[1], "-e") == 0) {
        if (argc < 3) {
            std::cerr << "missing file name: try '" << argv[0] << " -h' for more information."
                      << std::endl;
            return 1;
        }
        return std::strcmp(argv[1], "-c") == 0 ? run_compress(argv[2]) : run_extract(argv[2]);
    }

    std::cerr << "unknown option: try '" << argv[0] << " -h' for more information." << std::endl;
    return 1;
}
