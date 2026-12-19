// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <cstddef>
#include <vector>

#include "filesystem.h"
#include "model/Element.h"

struct GoodnotesPdfImportResult {
    fs::path background;
    std::vector<std::vector<ElementPtr>> pages;
    size_t pens = 0;
    size_t highlighters = 0;
    size_t images = 0;
    size_t textBoxes = 0;
    size_t retained = 0;
};

// Writes a cleaned background to the staging file only if an annotation was converted.
// Throws on a document-level error. Unrecognised annotations stay in the background.
GoodnotesPdfImportResult importGoodnotesPdf(const fs::path& source, const fs::path& stagedBackground);
