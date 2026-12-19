// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <memory>

class Image;
class QPDFObjectHandle;

namespace goodnotes {

// The bounds are the annotation's complete rectangle in displayed Xournal++ page coordinates.
// Returns null if the stamp should stay in the PDF background.
auto importImageStamp(QPDFObjectHandle annotation, int clockwisePageRotation, double x, double y, double width,
                      double height) -> std::unique_ptr<Image>;

}  // namespace goodnotes
