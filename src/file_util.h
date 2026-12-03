#ifndef HUFFMAN_FILE_UTIL_H
#define HUFFMAN_FILE_UTIL_H

#include <unistd.h>

#include <atomic>
#include <cstdio>
#include <string>

namespace huffman {
namespace internal {

// 临时输出文件：写入 <final>.tmp.<pid>.<seq>，成功后 rename 覆盖目标。
// 析构时若未 commit 会自动删除临时文件，保证失败不留下半成品，
// 也不会在解码失败时提前截断已存在的输出文件。
class TempOutput {
public:
    explicit TempOutput(const std::string &final_path)
        : final_path_(final_path),
          temp_path_(make_temp_path(final_path)),
          committed_(false) {}

    ~TempOutput() {
        if (!committed_)
            std::remove(temp_path_.c_str());
    }

    TempOutput(const TempOutput &) = delete;
    TempOutput &operator=(const TempOutput &) = delete;

    const std::string &path() const { return temp_path_; }

    bool commit() {
        if (std::rename(temp_path_.c_str(), final_path_.c_str()) != 0)
            return false;
        committed_ = true;
        return true;
    }

private:
    static std::string make_temp_path(const std::string &final_path) {
        static std::atomic<unsigned long> seq(0);
        return final_path + ".tmp." +
               std::to_string(static_cast<long long>(::getpid())) + "." +
               std::to_string(seq.fetch_add(1));
    }

    std::string final_path_;
    std::string temp_path_;
    bool committed_;
};

} // namespace internal
} // namespace huffman

#endif
