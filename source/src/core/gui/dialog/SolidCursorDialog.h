#pragma once

#include <gtk/gtk.h>

#include "util/raii/GtkWindowUPtr.h"

class Control;

class SolidCursorDialog {
public:
    explicit SolidCursorDialog(Control* control);
    GtkWindow* getWindow() const { return window.get(); }

private:
    void respond(int response);
    void draw(GtkWidget* widget, cairo_t* cr) const;
    GdkRGBA color() const;
    Control* control;
    xoj::util::GtkWindowUPtr window;
    GtkRange* diameter;
    GtkRange* opacity;
    GtkColorChooser* chooser;
};
