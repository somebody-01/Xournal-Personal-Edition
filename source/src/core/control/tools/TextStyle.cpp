// SPDX-License-Identifier: GPL-2.0-or-later
#include "TextStyle.h"

#include "model/Text.h"
#include "undo/ColorUndoAction.h"
#include "undo/FontUndoAction.h"
#include "undo/GroupUndoAction.h"

namespace xoj {
auto applyTextStyle(const std::vector<Element*>& elements, const XojFont* font, std::optional<Color> color,
                    const PageRef& page, Layer* layer) -> UndoActionPtr {
    std::unique_ptr<FontUndoAction> fonts;
    std::unique_ptr<ColorUndoAction> colors;
    for (auto* element: elements) {
        auto* text = dynamic_cast<Text*>(element);
        if (!text) {
            continue;
        }
        const auto& oldFont = text->getFont();
        if (font && (oldFont.getName() != font->getName() || oldFont.getSize() != font->getSize())) {
            if (!fonts) {
                fonts = std::make_unique<FontUndoAction>(page, layer);
            }
            fonts->addStroke(text, oldFont, *font);
            text->setFont(*font);
        }
        // Loaded text can have a zero alpha byte. Both TextView and the journal writer use RGB only.
        const auto oldColor = text->getColor();
        if (color && (color->red != oldColor.red || color->green != oldColor.green || color->blue != oldColor.blue)) {
            if (!colors) {
                colors = std::make_unique<ColorUndoAction>(page, layer);
            }
            colors->addStroke(text, oldColor, *color);
            text->setColor(*color);
        }
    }
    if (!fonts) {
        return colors;
    }
    if (!colors) {
        return fonts;
    }
    auto group = std::make_unique<GroupUndoAction>();
    group->addAction(std::move(fonts));
    group->addAction(std::move(colors));
    return group;
}
}
