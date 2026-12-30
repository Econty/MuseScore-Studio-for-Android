// SPDX-License-Identifier: GPL-3.0-only
#include "../app/aac_export.h"
#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <vector>
#include <fcntl.h>
#include <unistd.h>
#include <sys/stat.h>
using namespace muse::android;
int main(int argc, char** argv)
{
    if (!aacExportAvailable()) return 77;
    int fd = argc > 1 ? open(argv[1], O_WRONLY | O_CREAT | O_TRUNC, 0600) : -1;
    FILE* file = nullptr;
    if (fd < 0) { file = std::tmpfile(); assert(file); fd = fileno(file); }
    std::atomic_bool cancelled{false};
    assert(encodeAac(fd, 44100, 128, cancelled, [&](const AacPcmSink& sink) {
        std::vector<int32_t> stereo(44100 * 2);
        // Original basic sine exercise; deliberately no copyrighted recording.
        for (size_t i = 0; i < stereo.size() / 2; ++i) stereo[i*2] = stereo[i*2+1] = int32_t(10000 * std::sin(i * 2 * 3.141592653589793 * 440.0 / 44100));
        return sink(stereo);
    }));
    struct stat st{};
    assert(fstat(fd, &st) == 0 && st.st_size > 1000);
    cancelled = true;
    assert(!encodeAac(fd, 44100, 128, cancelled, [](auto&) { return true; }));
    if (file) fclose(file); else close(fd);
}
