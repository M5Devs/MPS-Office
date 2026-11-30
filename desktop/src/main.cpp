// SPDX-License-Identifier: GPL-3.0-or-later
// Minimal native entry point; the UI toolkit plugs in above this.
#include "mps_core.hpp"

#include <cstdio>

int main(int argc, char** argv) {
    std::printf("MPS-Office desktop %s\n", std::string(mps::core::version_string()).c_str());

    const auto caps = mps::core::capabilities();
    std::printf("supported: text=%d spreadsheet=%d presentation=%d pdf=%d drawing=%d\n",
                caps.text, caps.spreadsheet, caps.presentation, caps.pdf, caps.drawing);

    if (argc < 2) {
        std::printf("usage: %s <document>\n", argv[0]);
        return 0;
    }

    const auto meta = mps::core::probe(argv[1]);
    if (!meta) {
        std::fprintf(stderr, "cannot read %s\n", argv[1]);
        return 1;
    }
    std::printf("%s: kind=%s size=%ju mime=%s\n", meta->title.c_str(),
                std::string(mps::core::to_string(meta->kind)).c_str(),
                static_cast<std::uintmax_t>(meta->size_bytes),
                meta->mime.empty() ? "(unknown)" : meta->mime.c_str());
    return 0;
}
