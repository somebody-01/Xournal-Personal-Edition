// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <memory>

class QPDFObjectHandle;
class Text;

namespace goodnotes {

// x, y, width and height describe the annotation in displayed page coordinates.
// An empty result leaves the original annotation in the attached PDF.
auto importTextBox(QPDFObjectHandle annotation, int clockwisePageRotation, double x, double y, double width,
                   double height) -> std::unique_ptr<Text>;

}  // namespace goodnotes
