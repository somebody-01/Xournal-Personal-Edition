// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <functional>
#include <optional>

#include <gtk/gtk.h>

#include "model/Font.h"
#include "util/Color.h"
#include "util/raii/GtkWindowUPtr.h"

class TextStyleDialog {
public:
    using Callback = std::function<void(const XojFont*, std::optional<Color>)>;
    TextStyleDialog(const XojFont& font, Color color, Callback onComplete);
    GtkWindow* getWindow() const { return window.get(); }

private:
    void respond(int response);
    void drawPreview(GtkWidget* widget, cairo_t* cr) const;

    Callback onComplete;
    xoj::util::GtkWindowUPtr window;
    GtkWidget* preview;
    XojFont font;
    Color color;
    bool fontPicked = false;
    bool colorPicked = false;
};
