#ifndef RWFILE_H
#define RWFILE_H

#include "head.h"

constexpr unsigned int RWSIZE = 8192;    // 文件读写缓冲区大小
constexpr unsigned int OCTET_SIZE = 256; // 八位组数组大小

// 文件权限
#define FILE_MODE (S_IRUSR | S_IWUSR | S_IRGRP | S_IROTH)

// RAII 文件封装。所有操作返回 bool，不再像旧实现那样在库代码里 exit()。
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
    // 刷新并关闭写文件
    bool close_write();
    // 关闭读文件
    void close_read();

    // 统计文件中每种字节出现的次数；成功时总和应等于文件长度
    bool cnt_each_octet();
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

    unsigned long long octet[OCTET_SIZE];

private:
    bool flush_buffer();

    unsigned char write_buffer[RWSIZE];
    int read_fd;
    int write_fd;
    unsigned int write_pos;
    unsigned long long file_size;
};

#endif
