#include <gtest/gtest.h>

#include <sys/stat.h>
#include <unistd.h>

#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <functional>
#include <iostream>
#include <iterator>
#include <string>
#include <vector>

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

void store_u32_le(std::string &out, std::size_t offset, std::uint32_t value)
{
    out[offset + 0] = static_cast<char>(value & 0xFFu);
    out[offset + 1] = static_cast<char>((value >> 8) & 0xFFu);
    out[offset + 2] = static_cast<char>((value >> 16) & 0xFFu);
    out[offset + 3] = static_cast<char>((value >> 24) & 0xFFu);
}

std::string make_v1_abba_archive()
{
    // 手工构造 v1 归档：'a' -> 0，'b' -> 1，各 1 bit；内容 "abba"。
    std::string archive;
    archive.push_back(static_cast<char>(3));
    archive += "txt";
    std::string table(1024, '\0');
    store_u32_le(table, static_cast<std::size_t>('a') * 4, 0x800000u);
    store_u32_le(table, static_cast<std::size_t>('b') * 4, 0x800010u);
    archive += table;
    archive.push_back(static_cast<char>(0x06)); // bits: 0,1,1,0
    archive.push_back(static_cast<char>(0x04)); // 4 位有效
    return archive;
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

TEST(HuffmanCompressTest, SkewedDataRoundTrip)
{
    TempDir dir;
    ASSERT_FALSE(dir.path().empty());

    // 斐波那契频率，v1 的 16 层限制会拒绝；v2 必须能正常压缩。
    const unsigned int fib[] = {1, 1, 2, 3, 5, 8, 13, 21, 34, 55,
                                89, 144, 233, 377, 610, 987, 1597, 2584};
    std::string data;
    for (unsigned int i = 0; i < sizeof(fib) / sizeof(fib[0]); ++i)
        data.append(fib[i], static_cast<char>(i));

    const std::string input = dir.file("skewed.bin");
    const std::string archive = dir.file("skewed.rjf");
    const std::string output = dir.file("skewed.out");
    ASSERT_TRUE(write_file(input, data));
    ASSERT_TRUE(expect_status(huffman::compress_file(input, archive), huffman::Status::Ok));

    huffman::ArchiveInfo info;
    ASSERT_TRUE(expect_status(huffman::inspect_archive(archive, info), huffman::Status::Ok));
    EXPECT_EQ(2u, info.format_version);
    EXPECT_EQ(data.size(), info.original_size);

    ASSERT_TRUE(expect_status(huffman::extract_file(archive, output), huffman::Status::Ok));
    std::string restored;
    ASSERT_TRUE(read_file(output, restored));
    EXPECT_TRUE(data == restored);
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

TEST(HuffmanCompressTest, CorruptCrcKeepsExistingOutput)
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
    bytes[bytes.size() - 1] ^= 0xFF; // 破坏 v2 CRC 尾部
    ASSERT_TRUE(write_file(corrupt, bytes));
    ASSERT_TRUE(write_file(output, "KEEP"));

    const huffman::Status status = huffman::extract_file(corrupt, output);
    EXPECT_TRUE(status == huffman::Status::CorruptedData ||
                status == huffman::Status::InvalidFormat);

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

TEST(HuffmanCompressTest, V2ArchiveMagicAndInfo)
{
    TempDir dir;
    ASSERT_FALSE(dir.path().empty());

    std::string data;
    for (int i = 0; i < 100; ++i)
        data += "v2 archive magic and header test.\n";
    const std::string input = dir.file("magic.txt");
    const std::string archive = dir.file("magic.rjf");
    ASSERT_TRUE(write_file(input, data));
    ASSERT_TRUE(expect_status(huffman::compress_file(input, archive), huffman::Status::Ok));

    std::string bytes;
    ASSERT_TRUE(read_file(archive, bytes));
    ASSERT_GE(bytes.size(), 4u);
    EXPECT_EQ("HUF2", bytes.substr(0, 4));

    huffman::ArchiveInfo info;
    ASSERT_TRUE(expect_status(huffman::inspect_archive(archive, info), huffman::Status::Ok));
    EXPECT_EQ(2u, info.format_version);
    EXPECT_EQ(data.size(), info.original_size);
    EXPECT_EQ("txt", info.file_type);
}

TEST(HuffmanCompressTest, V2LzCompressionRatio)
{
    TempDir dir;
    ASSERT_FALSE(dir.path().empty());

    const std::string paragraph =
        "Huffman coding assigns shorter codes to frequent symbols. "
        "A block-oriented LZ77 front end removes repeated substrings before entropy coding.\n";
    std::string data;
    for (int i = 0; i < 1000; ++i)
        data += paragraph;

    const std::string input = dir.file("lz.txt");
    const std::string archive = dir.file("lz.rjf");
    const std::string output = dir.file("lz.out");
    ASSERT_TRUE(write_file(input, data));
    ASSERT_TRUE(expect_status(huffman::compress_file(input, archive), huffman::Status::Ok));

    struct stat info;
    ASSERT_EQ(0, ::stat(archive.c_str(), &info));
    EXPECT_LT(static_cast<unsigned long long>(info.st_size),
              static_cast<unsigned long long>(data.size() / 3));

    ASSERT_TRUE(expect_status(huffman::extract_file(archive, output), huffman::Status::Ok));
    std::string restored;
    ASSERT_TRUE(read_file(output, restored));
    EXPECT_TRUE(data == restored);
}

TEST(HuffmanCompressTest, V2StoredRandomData)
{
    TempDir dir;
    ASSERT_FALSE(dir.path().empty());

    std::string data;
    std::uint32_t value = 0x12345678u;
    for (int i = 0; i < 8192; ++i) {
        value = value * 1103515245u + 12345u;
        data.push_back(static_cast<char>((value >> 16) & 0xFFu));
    }

    const std::string input = dir.file("random.bin");
    const std::string archive = dir.file("random.rjf");
    const std::string output = dir.file("random.out");
    ASSERT_TRUE(write_file(input, data));
    ASSERT_TRUE(expect_status(huffman::compress_file(input, archive), huffman::Status::Ok));

    struct stat info;
    ASSERT_EQ(0, ::stat(archive.c_str(), &info));
    EXPECT_LE(static_cast<unsigned long long>(info.st_size),
              static_cast<unsigned long long>(data.size() + 64));

    ASSERT_TRUE(expect_status(huffman::extract_file(archive, output), huffman::Status::Ok));
    std::string restored;
    ASSERT_TRUE(read_file(output, restored));
    EXPECT_TRUE(data == restored);
}

TEST(HuffmanCompressTest, V2RleRuns)
{
    TempDir dir;
    ASSERT_FALSE(dir.path().empty());

    const std::string data(100000, '\0');
    const std::string input = dir.file("zeros.bin");
    const std::string archive = dir.file("zeros.rjf");
    const std::string output = dir.file("zeros.out");
    ASSERT_TRUE(write_file(input, data));
    ASSERT_TRUE(expect_status(huffman::compress_file(input, archive), huffman::Status::Ok));

    struct stat info;
    ASSERT_EQ(0, ::stat(archive.c_str(), &info));
    EXPECT_LT(static_cast<unsigned long long>(info.st_size), 256ULL);

    ASSERT_TRUE(expect_status(huffman::extract_file(archive, output), huffman::Status::Ok));
    std::string restored;
    ASSERT_TRUE(read_file(output, restored));
    EXPECT_TRUE(data == restored);
}


TEST(HuffmanCompressTest, V2BlockBoundaries)
{
    TempDir dir;
    ASSERT_FALSE(dir.path().empty());

    const std::size_t sizes[] = {65535, 65536, 65537, 131072};
    const std::string unit = "The quick brown fox jumps over the lazy dog. ";
    for (std::size_t i = 0; i < sizeof(sizes) / sizeof(sizes[0]); ++i) {
        std::string data;
        while (data.size() < sizes[i])
            data += unit;
        data.resize(sizes[i]);
        const std::string name = "block_" + std::to_string(sizes[i]) + ".txt";
        round_trip(dir.path(), name, data);
    }
}

TEST(HuffmanCompressTest, V2TruncatedArchiveKeepsExistingOutput)
{
    TempDir dir;
    ASSERT_FALSE(dir.path().empty());

    const std::string input = dir.file("trunc.txt");
    const std::string archive = dir.file("trunc.rjf");
    const std::string corrupt = dir.file("trunc_corrupt.rjf");
    const std::string output = dir.file("trunc.out");
    ASSERT_TRUE(write_file(input, "truncated archive test data"));
    ASSERT_TRUE(expect_status(huffman::compress_file(input, archive), huffman::Status::Ok));

    std::string bytes;
    ASSERT_TRUE(read_file(archive, bytes));
    ASSERT_GT(bytes.size(), 3u);
    bytes.resize(bytes.size() - 3);
    ASSERT_TRUE(write_file(corrupt, bytes));
    ASSERT_TRUE(write_file(output, "KEEP"));

    const huffman::Status status = huffman::extract_file(corrupt, output);
    EXPECT_TRUE(status == huffman::Status::InvalidFormat ||
                status == huffman::Status::CorruptedData ||
                status == huffman::Status::ReadFailed);

    std::string after;
    ASSERT_TRUE(read_file(output, after));
    EXPECT_EQ("KEEP", after);
}

TEST(HuffmanCompressTest, LegacyV1ArchiveExtraction)
{
    TempDir dir;
    ASSERT_FALSE(dir.path().empty());

    const std::string archive = make_v1_abba_archive();

    const std::string archive_path = dir.file("legacy_v1.rjf");
    const std::string output = dir.file("legacy.out");
    ASSERT_TRUE(write_file(archive_path, archive));

    huffman::ArchiveInfo info;
    ASSERT_TRUE(expect_status(huffman::inspect_archive(archive_path, info), huffman::Status::Ok));
    EXPECT_EQ(1u, info.format_version);
    EXPECT_EQ("txt", info.file_type);
    EXPECT_EQ(0ULL, info.original_size);

    ASSERT_TRUE(expect_status(huffman::extract_file(archive_path, output), huffman::Status::Ok));
    std::string restored;
    ASSERT_TRUE(read_file(output, restored));
    EXPECT_EQ("abba", restored);
}


TEST(HuffmanCompressTest, V2HuffmanOnlyBlock)
{
    TempDir dir;
    ASSERT_FALSE(dir.path().empty());

    // 64 符号、3 阶 de Bruijn 序列的前 64KB：3-gram 全唯一，LZ 找不到匹配，
    // 因而会落到纯 Huffman 块模式（mode=2）。
    const unsigned int k = 64;
    const unsigned int n = 3;
    std::vector<unsigned int> a(k * n, 0);
    std::string sequence;
    std::function<void(unsigned int, unsigned int)> db =
        [&](unsigned int t, unsigned int p) {
            if (t > n) {
                if (n % p == 0) {
                    for (unsigned int i = 1; i <= p; ++i)
                        sequence.push_back(static_cast<char>(a[i]));
                }
            } else {
                a[t] = a[t - p];
                db(t + 1, p);
                for (unsigned int j = a[t - p] + 1; j < k; ++j) {
                    a[t] = j;
                    db(t + 1, t);
                }
            }
        };
    db(1, 1);
    ASSERT_GE(sequence.size(), 65536u);
    sequence.resize(65536);

    const std::string input = dir.file("debruijn.bin");
    const std::string archive = dir.file("debruijn.rjf");
    const std::string output = dir.file("debruijn.out");
    ASSERT_TRUE(write_file(input, sequence));
    ASSERT_TRUE(expect_status(huffman::compress_file(input, archive), huffman::Status::Ok));

    std::string bytes;
    ASSERT_TRUE(read_file(archive, bytes));
    ASSERT_GT(bytes.size(), 26u);
    const std::size_t type_len = static_cast<unsigned char>(bytes[14]);
    const std::size_t mode_offset = 15 + type_len + 8;
    ASSERT_LT(mode_offset, bytes.size());
    EXPECT_EQ(2u, static_cast<unsigned char>(bytes[mode_offset]));

    ASSERT_TRUE(expect_status(huffman::extract_file(archive, output), huffman::Status::Ok));
    std::string restored;
    ASSERT_TRUE(read_file(output, restored));
    EXPECT_TRUE(sequence == restored);
}


TEST(HuffmanCompressTest, BufferRoundTripText)
{
    std::string input;
    for (int i = 0; i < 500; ++i)
        input += "in-memory compression keeps this data intact.\n";

    std::string archive = "KEEP";
    std::string output = "KEEP";
    ASSERT_TRUE(expect_status(huffman::compress_buffer(input, archive, "txt"),
                              huffman::Status::Ok));
    ASSERT_GE(archive.size(), 4u);
    EXPECT_EQ("HUF2", archive.substr(0, 4));

    ASSERT_TRUE(expect_status(huffman::extract_buffer(archive, output),
                              huffman::Status::Ok));
    EXPECT_TRUE(input == output);

    // 原始指针重载
    std::string archive2;
    std::string output2;
    ASSERT_TRUE(expect_status(
        huffman::compress_buffer(reinterpret_cast<const unsigned char *>(input.data()),
                                 input.size(), archive2),
        huffman::Status::Ok));
    ASSERT_TRUE(expect_status(
        huffman::extract_buffer(reinterpret_cast<const unsigned char *>(archive2.data()),
                                archive2.size(), output2),
        huffman::Status::Ok));
    EXPECT_TRUE(input == output2);

    // std::vector<unsigned char> 二进制重载
    std::vector<unsigned char> raw(input.begin(), input.end());
    std::vector<unsigned char> archive_vec;
    std::vector<unsigned char> output_vec;
    ASSERT_TRUE(expect_status(huffman::compress_buffer(raw, archive_vec, "bin"),
                              huffman::Status::Ok));
    ASSERT_TRUE(expect_status(huffman::extract_buffer(archive_vec, output_vec),
                              huffman::Status::Ok));
    EXPECT_TRUE(raw == output_vec);
}

TEST(HuffmanCompressTest, BufferBinaryAndRuns)
{
    std::string data;
    std::uint32_t value = 0x5A5A1234u;
    for (int i = 0; i < 200000; ++i) {
        value = value * 1103515245u + 12345u;
        data.push_back(static_cast<char>((value >> 16) & 0xFFu));
    }

    std::string archive;
    std::string output;
    ASSERT_TRUE(expect_status(huffman::compress_buffer(data, archive), huffman::Status::Ok));
    ASSERT_TRUE(expect_status(huffman::extract_buffer(archive, output), huffman::Status::Ok));
    EXPECT_TRUE(data == output);

    const std::string runs(100000, '\0');
    archive.clear();
    output.clear();
    ASSERT_TRUE(expect_status(huffman::compress_buffer(runs, archive), huffman::Status::Ok));
    EXPECT_LT(archive.size(), 256u);
    ASSERT_TRUE(expect_status(huffman::extract_buffer(archive, output), huffman::Status::Ok));
    EXPECT_TRUE(runs == output);

    // vector 重载 + 随机二进制（含 NUL）
    std::vector<unsigned char> raw(data.begin(), data.end());
    std::vector<unsigned char> archive_vec;
    std::vector<unsigned char> output_vec;
    ASSERT_TRUE(expect_status(huffman::compress_buffer(raw, archive_vec), huffman::Status::Ok));
    ASSERT_TRUE(expect_status(huffman::extract_buffer(archive_vec, output_vec),
                              huffman::Status::Ok));
    EXPECT_TRUE(raw == output_vec);
}

TEST(HuffmanCompressTest, BufferFileInterop)
{
    TempDir dir;
    ASSERT_FALSE(dir.path().empty());

    std::string data;
    for (int i = 0; i < 500; ++i)
        data += "buffer and file APIs should produce compatible archives.\n";

    const std::string input = dir.file("interop.txt");
    const std::string buffer_archive_path = dir.file("buffer.rjf");
    const std::string file_archive_path = dir.file("file.rjf");
    const std::string restored_from_buffer = dir.file("buffer.out");
    const std::string restored_from_file = dir.file("file.out");
    ASSERT_TRUE(write_file(input, data));

    // memory compress -> file extract
    std::string archive;
    ASSERT_TRUE(expect_status(huffman::compress_buffer(data, archive, "txt"),
                              huffman::Status::Ok));
    ASSERT_TRUE(write_file(buffer_archive_path, archive));
    huffman::ArchiveInfo info;
    ASSERT_TRUE(expect_status(huffman::inspect_archive(buffer_archive_path, info),
                              huffman::Status::Ok));
    EXPECT_EQ(2u, info.format_version);
    EXPECT_EQ("txt", info.file_type);
    EXPECT_EQ(data.size(), info.original_size);
    ASSERT_TRUE(expect_status(huffman::extract_file(buffer_archive_path, restored_from_buffer),
                              huffman::Status::Ok));
    std::string restored;
    ASSERT_TRUE(read_file(restored_from_buffer, restored));
    EXPECT_TRUE(data == restored);

    // file compress -> memory extract
    ASSERT_TRUE(expect_status(huffman::compress_file(input, file_archive_path),
                              huffman::Status::Ok));
    std::string file_archive;
    ASSERT_TRUE(read_file(file_archive_path, file_archive));
    std::string memory_output;
    ASSERT_TRUE(expect_status(huffman::extract_buffer(file_archive, memory_output),
                              huffman::Status::Ok));
    EXPECT_TRUE(data == memory_output);
}

TEST(HuffmanCompressTest, BufferLegacyV1)
{
    const std::string archive = make_v1_abba_archive();
    std::string output = "KEEP";
    ASSERT_TRUE(expect_status(huffman::extract_buffer(archive, output), huffman::Status::Ok));
    EXPECT_EQ("abba", output);
}

TEST(HuffmanCompressTest, BufferErrors)
{
    std::string archive = "KEEP";
    ASSERT_TRUE(expect_status(huffman::compress_buffer(std::string(), archive),
                              huffman::Status::EmptyInput));
    EXPECT_EQ("KEEP", archive);

    archive = "KEEP";
    ASSERT_TRUE(expect_status(huffman::compress_buffer(nullptr, 5, archive),
                              huffman::Status::InvalidArgument));
    EXPECT_EQ("KEEP", archive);

    const std::string bad_archive(100, '\xFF');
    std::string output = "KEEP";
    EXPECT_TRUE(huffman::extract_buffer(bad_archive, output) != huffman::Status::Ok);
    EXPECT_EQ("KEEP", output);

    const std::string empty_archive;
    EXPECT_TRUE(expect_status(huffman::extract_buffer(empty_archive, output),
                              huffman::Status::InvalidFormat));
    EXPECT_EQ("KEEP", output);

    const std::vector<unsigned char> empty_vec;
    std::vector<unsigned char> vector_archive(5, 0xAA);
    ASSERT_TRUE(expect_status(huffman::compress_buffer(empty_vec, vector_archive),
                              huffman::Status::EmptyInput));
    EXPECT_EQ(5u, vector_archive.size());
    EXPECT_EQ(0xAA, vector_archive[0]);
}


int main(int argc, char **argv)
{
    ::testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}
