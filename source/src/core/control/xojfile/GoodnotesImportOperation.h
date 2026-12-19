#pragma once

#include <cstddef>

#include "filesystem.h"

struct GoodnotesImportStats {
    size_t pens{};
    size_t highlighters{};
    size_t images{};
    size_t textBoxes{};
    size_t retained{};
};

// Creates one new native journal with an embedded PDF. Throws std::exception on failure.
GoodnotesImportStats importGoodnotesPdfToXopp(const fs::path& sourcePdf, const fs::path& destinationXopp);
