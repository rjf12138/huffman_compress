#ifndef RWFILE_H
#define RWFILE_H

#include <cstddef>
#include <vector>

#include "head.h"

constexpr unsigned int RWSIZE = 8192; // v1 解码/读缓冲区大小

// 文件权限
#define FILE_MODE (S_IRUSR | S_IWUSR | S_IRGRP | S_IROTH)

// 文件/内存双模式 I/O 封装。所有操作返回 bool，不调用 exit()。
// 内存模式用于对外的 compress_buffer / extract_buffer。
class RWFile {
public:
    RWFile();
    ~RWFile();

    RWFile(const RWFile &) = delete;
    RWFile &operator=(const RWFile &) = delete;

    // 以只读方式打开普通文件
    bool open_read_only(const char *file);
    // 以只写方式创建/截断文件
    bool open_write_only(const char *file);
    // 内存读源；data 在调用期间必须保持有效
    bool open_memory_read(const unsigned char *data, std::size_t size);
    // 内存写目标；out 由调用方持有
    bool open_memory_write(std::vector<unsigned char> &out);
    // 刷新并关闭写文件/结束内存写
    bool close_write();
    // 关闭读文件
    void close_read();

    // 最多读取 RWSIZE 字节；len 为实际读取长度，EOF 时 len == 0
    bool read_from_file(unsigned char buffer[], unsigned int &len);
    // 精确读取 len 字节
    bool read_specific_byte(unsigned char buffer[], unsigned int len);
    // 写入一个字节（内部带 8KB 缓冲）
    bool write_byte(unsigned char ch);
    // 写入一段字节
    bool write_bytes(const unsigned char *data, unsigned int len);
    // 将缓冲区数据刷入文件
    bool flush();

    // 将读指针重置到文件开头
    bool rewind_read();
    // 当前读指针位置
    bool tell_read(unsigned long long &pos) const;
    // 打开时记录的读文件长度
    bool file_length(unsigned long long &len) const;

private:
    bool flush_buffer();

    unsigned char write_buffer[RWSIZE];
    int read_fd;
    int write_fd;
    unsigned int write_pos;
    unsigned long long file_size;

    bool mem_read_mode;
    const unsigned char *mem_read_data;
    std::size_t mem_read_size;
    std::size_t mem_read_pos;

    bool mem_write_mode;
    std::vector<unsigned char> *mem_write_data;
};

#endif
