#ifndef PB_LIGHT_CONFIG_VALIDATION_H
#define PB_LIGHT_CONFIG_VALIDATION_H

#include <cerrno>
#include <cstdio>
#include <cstring>
#include <string>

// Generated pixel IDs and sizes must match the configuration validated at build time.
inline bool PBValidateLightConfigFile(const char* path, const unsigned char* expected,
                                     std::size_t expectedSize, bool expectedPresent,
                                     std::string& error) {
    errno = 0;
    std::FILE* file = std::fopen(path, "rb");
    if (!file) {
        if (errno == ENOENT && !expectedPresent) return true;
        error = std::string(path) + ": " +
            (errno == ENOENT ? "configuration is missing; regenerate the header" : std::strerror(errno));
        return false;
    }

    bool matches = expectedPresent;
    std::size_t offset = 0;
    unsigned char buffer[1024];
    std::size_t count;
    while ((count = std::fread(buffer, 1, sizeof(buffer), file)) != 0) {
        for (std::size_t i = 0; i < count; ++i) {
            if (offset >= expectedSize || buffer[i] != expected[offset]) matches = false;
            ++offset;
        }
    }
    const bool readError = std::ferror(file) != 0;
    std::fclose(file);
    if (readError) {
        error = std::string(path) + ": unable to read configuration";
        return false;
    }
    if (!matches || offset != expectedSize) {
        error = std::string(path) +
            ": configuration differs from the validated build; regenerate the header and rebuild";
        return false;
    }
    return true;
}

#endif
