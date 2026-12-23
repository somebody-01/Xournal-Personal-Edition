// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <optional>
#include <vector>

#include "model/PageRef.h"
#include "undo/UndoAction.h"
#include "util/Color.h"

class Element;
class Layer;
class XojFont;

namespace xoj {
// Apply just the chosen properties to text boxes in a mixed selection, in a single undo step.
auto applyTextStyle(const std::vector<Element*>& elements, const XojFont* font, std::optional<Color> color,
                    const PageRef& page, Layer* layer) -> UndoActionPtr;
}
