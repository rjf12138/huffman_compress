#include <gtest/gtest.h>

#include <sys/stat.h>
#include <unistd.h>

#include <cstdlib>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>

#include "huffman.h"

namespace {

class TempDir {
public:
    TempDir()
    {
        char tmpl[] = "/tmp/huffman_compress_test_XXXXXX";
        char *created = ::mkdtemp(tmpl);
        path_ = created ? created : "";
    }

    ~TempDir()
    {
        if (!path_.empty()) {
            std::string cmd = "rm -rf '" + path_ + "'";
            const int rc = std::system(cmd.c_str());
            (void)rc;
        }
    }

    const std::string &path() const { return path_; }
    std::string file(const std::string &name) const { return path_ + "/" + name; }

private:
    std::string path_;
};

bool write_file(const std::string &path, const std::string &data)
{
    std::ofstream out(path.c_str(), std::ios::binary);
    if (!out)
        return false;
    out.write(data.data(), static_cast<std::streamsize>(data.size()));
    return out.good();
}

bool read_file(const std::string &path, std::string &data)
{
    std::ifstream in(path.c_str(), std::ios::binary);
    if (!in)
        return false;
    data.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    return true;
}

bool file_exists(const std::string &path)
{
    struct stat info;
    return ::stat(path.c_str(), &info) == 0;
}

bool expect_status(huffman::Status actual, huffman::Status expected)
{
    if (actual == expected)
        return true;
    std::cerr << "expected " << huffman::status_message(expected)
              << ", got " << huffman::status_message(actual) << std::endl;
    return false;
}

void round_trip(const std::string &dir, const std::string &name, const std::string &data)
{
    const std::string input = dir + "/" + name;
    const std::string archive = input + ".rjf";
    const std::string output = dir + "/" + name + ".restored";

    ASSERT_TRUE(write_file(input, data));
    ASSERT_TRUE(expect_status(huffman::compress_file(input, archive), huffman::Status::Ok));
    ASSERT_TRUE(file_exists(archive));
    ASSERT_TRUE(expect_status(huffman::extract_file(archive, output), huffman::Status::Ok));

    std::string restored;
    ASSERT_TRUE(read_file(output, restored));
    ASSERT_EQ(data.size(), restored.size());
    EXPECT_TRUE(data == restored);
}

} // namespace

TEST(HuffmanCompressTest, RoundTripText)
{
    TempDir dir;
    ASSERT_FALSE(dir.path().empty());

    std::string data;
    for (int i = 0; i < 500; ++i)
        data += "The quick brown fox jumps over the lazy dog.\n";
    round_trip(dir.path(), "text.txt", data);

    huffman::ArchiveInfo info;
    ASSERT_TRUE(expect_status(huffman::inspect_archive(dir.file("text.txt.rjf"), info),
                              huffman::Status::Ok));
    EXPECT_EQ("txt", info.file_type);
    EXPECT_GT(info.payload_size, 0ULL);
}

TEST(HuffmanCompressTest, RoundTripAllByteValues)
{
    TempDir dir;
    ASSERT_FALSE(dir.path().empty());

    std::string data;
    data.reserve(200000);
    for (int i = 0; i < 256; ++i)
        data.push_back(static_cast<char>(i));

    unsigned int value = 0x12345678u;
    while (data.size() < 200000) {
        value = value * 1103515245u + 12345u;
        data.push_back(static_cast<char>((value >> 16) & 0xFFu));
    }
    round_trip(dir.path(), "random.bin", data);
}

TEST(HuffmanCompressTest, SingleSymbolData)
{
    TempDir dir;
    ASSERT_FALSE(dir.path().empty());

    const std::string data(100000, 'x');
    round_trip(dir.path(), "single.txt", data);

    struct stat info;
    ASSERT_EQ(0, ::stat(dir.file("single.txt.rjf").c_str(), &info));
    EXPECT_LT(static_cast<unsigned long long>(info.st_size),
              static_cast<unsigned long long>(data.size()));
}

TEST(HuffmanCompressTest, TinyFiles)
{
    TempDir dir;
    ASSERT_FALSE(dir.path().empty());

    round_trip(dir.path(), "one.bin", std::string(1, 'a'));
    round_trip(dir.path(), "two.bin", std::string("ab"));
    round_trip(dir.path(), "three.bin", std::string("abc"));
}

TEST(HuffmanCompressTest, ReadWriteBlockBoundaries)
{
    TempDir dir;
    ASSERT_FALSE(dir.path().empty());

    // 全 'a' 时每字节 1 bit，压缩数据区约为 ceil(n/8)+1。
    // 这三组大小刚好覆盖 payload 8191 / 8192 / 8193 的块边界。
    const unsigned int sizes[] = {65520u, 65528u, 65536u};
    for (unsigned int i = 0; i < sizeof(sizes) / sizeof(sizes[0]); ++i) {
        std::string name = "block_" + std::to_string(sizes[i]) + ".bin";
        round_trip(dir.path(), name, std::string(sizes[i], 'a'));
    }
}

TEST(HuffmanCompressTest, EmptyInputRejected)
{
    TempDir dir;
    ASSERT_FALSE(dir.path().empty());

    const std::string input = dir.file("empty.txt");
    const std::string archive = dir.file("empty.rjf");
    ASSERT_TRUE(write_file(input, ""));
    ASSERT_TRUE(expect_status(huffman::compress_file(input, archive),
                              huffman::Status::EmptyInput));
    EXPECT_FALSE(file_exists(archive));
}

TEST(HuffmanCompressTest, SkewedDataRejected)
{
    TempDir dir;
    ASSERT_FALSE(dir.path().empty());

    // 斐波那契频率构造最大深度 17 的 Huffman 树，超过格式支持的 16 层。
    const unsigned int fib[] = {1, 1, 2, 3, 5, 8, 13, 21, 34, 55,
                                89, 144, 233, 377, 610, 987, 1597, 2584};
    std::string data;
    for (unsigned int i = 0; i < sizeof(fib) / sizeof(fib[0]); ++i)
        data.append(fib[i], static_cast<char>(i));

    const std::string input = dir.file("skewed.bin");
    const std::string archive = dir.file("skewed.rjf");
    ASSERT_TRUE(write_file(input, data));
    ASSERT_TRUE(expect_status(huffman::compress_file(input, archive),
                              huffman::Status::DepthLimitExceeded));
    EXPECT_FALSE(file_exists(archive));
}

TEST(HuffmanCompressTest, CorruptArchiveKeepsExistingOutput)
{
    TempDir dir;
    ASSERT_FALSE(dir.path().empty());

    const std::string archive = dir.file("garbage.rjf");
    const std::string output = dir.file("output.txt");
    ASSERT_TRUE(write_file(archive, std::string(2000, '\xFF')));
    ASSERT_TRUE(write_file(output, "KEEP"));

    const huffman::Status status = huffman::extract_file(archive, output);
    EXPECT_TRUE(status == huffman::Status::InvalidFormat ||
                status == huffman::Status::CorruptedData);

    std::string after;
    ASSERT_TRUE(read_file(output, after));
    EXPECT_EQ("KEEP", after);
}

TEST(HuffmanCompressTest, CorruptTailMarkerKeepsExistingOutput)
{
    TempDir dir;
    ASSERT_FALSE(dir.path().empty());

    const std::string input = dir.file("data.txt");
    const std::string archive = dir.file("data.rjf");
    const std::string corrupt = dir.file("corrupt.rjf");
    const std::string output = dir.file("output.txt");
    ASSERT_TRUE(write_file(input, "hello huffman"));
    ASSERT_TRUE(expect_status(huffman::compress_file(input, archive), huffman::Status::Ok));

    std::string bytes;
    ASSERT_TRUE(read_file(archive, bytes));
    ASSERT_FALSE(bytes.empty());
    bytes[bytes.size() - 1] = '\0'; // 0 不是合法的尾部标记
    ASSERT_TRUE(write_file(corrupt, bytes));
    ASSERT_TRUE(write_file(output, "KEEP"));

    EXPECT_TRUE(expect_status(huffman::extract_file(corrupt, output),
                              huffman::Status::InvalidFormat));

    std::string after;
    ASSERT_TRUE(read_file(output, after));
    EXPECT_EQ("KEEP", after);
}

TEST(HuffmanCompressTest, MissingInputFile)
{
    TempDir dir;
    ASSERT_FALSE(dir.path().empty());

    EXPECT_TRUE(expect_status(huffman::compress_file(dir.file("missing.txt"),
                                                     dir.file("missing.rjf")),
                              huffman::Status::OpenInputFailed));
}

TEST(HuffmanCompressTest, ArchiveWithoutExtension)
{
    TempDir dir;
    ASSERT_FALSE(dir.path().empty());

    const std::string input = dir.file("noext");
    const std::string archive = dir.file("noext.rjf");
    const std::string output = dir.file("noext.restored");
    ASSERT_TRUE(write_file(input, "no extension here"));

    ASSERT_TRUE(expect_status(huffman::compress_file(input, archive), huffman::Status::Ok));

    huffman::ArchiveInfo info;
    ASSERT_TRUE(expect_status(huffman::inspect_archive(archive, info), huffman::Status::Ok));
    EXPECT_EQ("", info.file_type);

    ASSERT_TRUE(expect_status(huffman::extract_file(archive, output), huffman::Status::Ok));
    std::string restored;
    ASSERT_TRUE(read_file(output, restored));
    EXPECT_EQ("no extension here", restored);
}

TEST(HuffmanCompressTest, PathHelpers)
{
    EXPECT_EQ("/a/b.rjf", huffman::make_archive_path("/a/b.txt"));
    EXPECT_EQ("/a/b.tar.rjf", huffman::make_archive_path("/a/b.tar.gz"));
    EXPECT_EQ("/a/b.rjf", huffman::make_archive_path("/a/b"));
    EXPECT_EQ("/a/.bashrc.rjf", huffman::make_archive_path("/a/.bashrc"));

    EXPECT_EQ("/a/b.txt", huffman::make_extract_path("/a/b.rjf", "txt"));
    EXPECT_EQ("/a/b", huffman::make_extract_path("/a/b.rjf", ""));
    EXPECT_EQ("/a/b.out", huffman::make_extract_path("/a/b", ""));
    EXPECT_EQ("/a/b.txt", huffman::make_extract_path("/a/b", "txt"));
}

int main(int argc, char **argv)
{
    ::testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}
