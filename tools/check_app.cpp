#include "storage/app_image.hpp"
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace {

bool read(void *context, uint8_t *buffer, size_t count) {
    return std::fread(buffer, 1, count, static_cast<FILE *>(context)) == count;
}
}

int main(int argc, char **argv) {
    if (argc != 3 && argc != 4)
        return 2;

    char      *end = nullptr;
    const auto hot = std::strtoull(argv[2], &end, 0);

    if (!end || *end || hot > UINT32_MAX)
        return 2;

    uint8_t build_id[20] {};

    if (argc == 4) {
        if (std::strlen(argv[3]) != 40)
            return 2;

        for (unsigned i = 0; i < 20; ++i) {
            char       byte[] = { argv[3][i * 2], argv[3][i * 2 + 1], 0 };
            const auto value = std::strtoul(byte, &end, 16);

            if (*end || value > 255)
                return 2;

            build_id[i] = uint8_t(value);
        }
    }

    FILE *file = std::fopen(argv[1], "rb");

    if (!file)
        return 2;
    if (std::fseek(file, 0, SEEK_END)) {
        std::fclose(file);
        return 2;
    }

    const long size = std::ftell(file);

    std::rewind(file);

    portaos::app::Image image;

    const auto error = size < 0 || uint64_t(size) > UINT32_MAX ? portaos::app::Error::Format : portaos::app::validate(read, file, uint32_t(size), uint32_t(hot), image, build_id);

    std::fclose(file);
    if (error != portaos::app::Error::None && image.count)
        return 3;
    return int(error);
}
