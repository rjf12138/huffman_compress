#include "head.h"
#include "rwfile.h"

RWFile::RWFile()
    : read_fd(-1), write_fd(-1), write_pos(0), file_size(0)
{
    for (unsigned int i = 0; i < OCTET_SIZE; ++i)
        octet[i] = 0;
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

    write_fd = ::open(file, O_WRONLY | O_CREAT | O_TRUNC, FILE_MODE);
    write_pos = 0;
    return write_fd >= 0;
}

bool RWFile::close_write()
{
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

bool RWFile::cnt_each_octet()
{
    for (unsigned int i = 0; i < OCTET_SIZE; ++i)
        octet[i] = 0;

    if (!rewind_read())
        return false;

    unsigned char data[RWSIZE];
    unsigned int len = 0;
    unsigned long long total = 0;
    for (;;) {
        if (!read_from_file(data, len))
            return false;
        if (len == 0)
            break;
        for (unsigned int i = 0; i < len; ++i)
            ++octet[data[i]];
        total += len;
    }
    return total == file_size;
}

bool RWFile::read_from_file(unsigned char buffer[], unsigned int &len)
{
    len = 0;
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
    if (read_fd < 0 || (buffer == nullptr && len != 0))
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
    for (unsigned int i = 0; i < len; ++i) {
        if (!write_byte(data[i]))
            return false;
    }
    return true;
}

bool RWFile::flush()
{
    return flush_buffer();
}

bool RWFile::flush_buffer()
{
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
    if (read_fd < 0)
        return false;
    return lseek(read_fd, 0, SEEK_SET) != static_cast<off_t>(-1);
}

bool RWFile::tell_read(unsigned long long &pos) const
{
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
    if (read_fd < 0)
        return false;
    len = file_size;
    return true;
}
