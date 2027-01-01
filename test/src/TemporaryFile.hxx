#ifndef TEMPORARYFILE_HXX
#define TEMPORARYFILE_HXX

#include <filesystem>
#include <string>
#include <system_error>

// A file in the temporary directory that is deleted at the end of the test.
struct TemporaryFile {
    std::filesystem::path path;

    explicit TemporaryFile(const std::string& name)
        : path(std::filesystem::temp_directory_path() / name) {
        std::filesystem::remove(path);
    }

    ~TemporaryFile() {
        std::error_code ignored;
        std::filesystem::remove(path, ignored);
    }

    std::string name() const { return path.string(); }
};

#endif
