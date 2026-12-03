#include "head.h"
#include "rwfile.h"

RWFile::RWFile()
    : read_fd(-1), write_fd(-1), write_pos(0), file_size(0),
      mem_read_mode(false), mem_read_data(nullptr), mem_read_size(0), mem_read_pos(0),
      mem_write_mode(false), mem_write_data(nullptr)
{
}

RWFile::~RWFile()
{
    if (write_fd >= 0) {
        flush_buffer();
        ::close(write_fd);
        write_fd = -1;
    }
    close_read();
}

bool RWFile::open_read_only(const char *file)
{
    if (file == nullptr || file[0] == '\0')
        return false;

    close_read();
    mem_read_mode = false;
    mem_read_data = nullptr;
    mem_read_size = 0;
    mem_read_pos = 0;

    read_fd = ::open(file, O_RDONLY);
    if (read_fd < 0)
        return false;

    struct stat info;
    if (fstat(read_fd, &info) != 0 || !S_ISREG(info.st_mode)) {
        close_read();
        return false;
    }
    file_size = static_cast<unsigned long long>(info.st_size);
    return true;
}

bool RWFile::open_write_only(const char *file)
{
    if (file == nullptr || file[0] == '\0')
        return false;

    if (write_fd >= 0) {
        if (!flush_buffer()) {
            ::close(write_fd);
            write_fd = -1;
            return false;
        }
        ::close(write_fd);
        write_fd = -1;
    }

    mem_write_mode = false;
    mem_write_data = nullptr;
    write_fd = ::open(file, O_WRONLY | O_CREAT | O_TRUNC, FILE_MODE);
    write_pos = 0;
    return write_fd >= 0;
}

bool RWFile::open_memory_read(const unsigned char *data, std::size_t size)
{
    if (data == nullptr && size != 0)
        return false;
    close_read();
    mem_read_mode = true;
    mem_read_data = data;
    mem_read_size = size;
    mem_read_pos = 0;
    return true;
}

bool RWFile::open_memory_write(std::vector<unsigned char> &out)
{
    if (write_fd >= 0) {
        if (!flush_buffer()) {
            ::close(write_fd);
            write_fd = -1;
            return false;
        }
        ::close(write_fd);
        write_fd = -1;
    }
    mem_write_mode = true;
    mem_write_data = &out;
    write_pos = 0;
    return true;
}

bool RWFile::close_write()
{
    if (mem_write_mode) {
        mem_write_mode = false;
        mem_write_data = nullptr;
        return true;
    }
    if (write_fd < 0)
        return true;
    bool ok = flush_buffer();
    if (::close(write_fd) != 0)
        ok = false;
    write_fd = -1;
    return ok;
}

void RWFile::close_read()
{
    if (read_fd >= 0) {
        ::close(read_fd);
        read_fd = -1;
    }
}

bool RWFile::read_from_file(unsigned char buffer[], unsigned int &len)
{
    len = 0;
    if (mem_read_mode) {
        const std::size_t remain = mem_read_size - mem_read_pos;
        const std::size_t n = remain < RWSIZE ? remain : RWSIZE;
        if (n != 0)
            std::memcpy(buffer, mem_read_data + mem_read_pos, n);
        mem_read_pos += n;
        len = static_cast<unsigned int>(n);
        return true;
    }
    if (read_fd < 0)
        return false;

    for (;;) {
        ssize_t n = ::read(read_fd, buffer, RWSIZE);
        if (n < 0) {
            if (errno == EINTR)
                continue;
            return false;
        }
        len = static_cast<unsigned int>(n);
        return true;
    }
}

bool RWFile::read_specific_byte(unsigned char buffer[], unsigned int len)
{
    if (buffer == nullptr && len != 0)
        return false;

    if (mem_read_mode) {
        if (static_cast<std::size_t>(len) > mem_read_size - mem_read_pos)
            return false;
        if (len != 0)
            std::memcpy(buffer, mem_read_data + mem_read_pos, len);
        mem_read_pos += len;
        return true;
    }
    if (read_fd < 0)
        return false;

    unsigned int done = 0;
    while (done < len) {
        ssize_t n = ::read(read_fd, buffer + done, len - done);
        if (n < 0) {
            if (errno == EINTR)
                continue;
            return false;
        }
        if (n == 0)
            return false;
        done += static_cast<unsigned int>(n);
    }
    return true;
}

bool RWFile::write_byte(unsigned char ch)
{
    if (mem_write_mode) {
        if (mem_write_data == nullptr)
            return false;
        mem_write_data->push_back(ch);
        return true;
    }
    if (write_fd < 0)
        return false;
    if (write_pos == RWSIZE && !flush_buffer())
        return false;
    write_buffer[write_pos++] = ch;
    return true;
}

bool RWFile::write_bytes(const unsigned char *data, unsigned int len)
{
    if (data == nullptr && len != 0)
        return false;
    if (len == 0)
        return true;
    if (mem_write_mode) {
        if (mem_write_data == nullptr)
            return false;
        mem_write_data->insert(mem_write_data->end(), data, data + len);
        return true;
    }
    if (write_fd < 0)
        return false;
    if (!flush_buffer())
        return false;

    unsigned int done = 0;
    while (done < len) {
        ssize_t n = ::write(write_fd, data + done, len - done);
        if (n < 0) {
            if (errno == EINTR)
                continue;
            return false;
        }
        if (n == 0)
            return false;
        done += static_cast<unsigned int>(n);
    }
    return true;
}

bool RWFile::flush()
{
    return flush_buffer();
}

bool RWFile::flush_buffer()
{
    if (mem_write_mode)
        return true;
    if (write_fd < 0)
        return write_pos == 0;

    unsigned int done = 0;
    while (done < write_pos) {
        ssize_t n = ::write(write_fd, write_buffer + done, write_pos - done);
        if (n < 0) {
            if (errno == EINTR)
                continue;
            return false;
        }
        if (n == 0)
            return false;
        done += static_cast<unsigned int>(n);
    }
    write_pos = 0;
    return true;
}

bool RWFile::rewind_read()
{
    if (mem_read_mode) {
        mem_read_pos = 0;
        return true;
    }
    if (read_fd < 0)
        return false;
    return lseek(read_fd, 0, SEEK_SET) != static_cast<off_t>(-1);
}

bool RWFile::tell_read(unsigned long long &pos) const
{
    if (mem_read_mode) {
        pos = static_cast<unsigned long long>(mem_read_pos);
        return true;
    }
    if (read_fd < 0)
        return false;
    off_t p = lseek(read_fd, 0, SEEK_CUR);
    if (p < 0)
        return false;
    pos = static_cast<unsigned long long>(p);
    return true;
}

bool RWFile::file_length(unsigned long long &len) const
{
    if (mem_read_mode) {
        len = static_cast<unsigned long long>(mem_read_size);
        return true;
    }
    if (read_fd < 0)
        return false;
    len = file_size;
    return true;
}
