// SPDX-License-Identifier: GPL-2.0-or-later
#include "TextStyleDialog.h"

#include <algorithm>
#include <utility>

#include "util/i18n.h"
#include "util/raii/CStringWrapper.h"

TextStyleDialog::TextStyleDialog(const XojFont& font, Color color, Callback onComplete):
        onComplete(std::move(onComplete)), window(GTK_WINDOW(gtk_dialog_new())), font(font), color(color) {
    auto* dialog = GTK_DIALOG(window.get());
    gtk_window_set_title(window.get(), _("Text style"));
    auto* grid = GTK_GRID(gtk_grid_new());
    gtk_container_set_border_width(GTK_CONTAINER(grid), 16);
    gtk_grid_set_row_spacing(grid, 12);
    gtk_grid_set_column_spacing(grid, 12);
    gtk_container_add(GTK_CONTAINER(gtk_dialog_get_content_area(dialog)), GTK_WIDGET(grid));
    auto addRow = [grid](int row, const char* title, GtkWidget* button) {
        auto* label = gtk_label_new(title);
        gtk_label_set_mnemonic_widget(GTK_LABEL(label), button);
        gtk_widget_set_halign(label, GTK_ALIGN_START);
        gtk_grid_attach(grid, label, 0, row, 1, 1);
        gtk_widget_set_hexpand(button, true);
        gtk_grid_attach(grid, button, 1, row, 1, 1);
    };

    auto* fontButton = gtk_font_button_new_with_font(font.asString().c_str());
    gtk_font_button_set_title(GTK_FONT_BUTTON(fontButton), _("Select font"));
    gtk_font_button_set_show_size(GTK_FONT_BUTTON(fontButton), true);
    addRow(0, _("Font"), fontButton);
    auto initial = Util::rgb_to_GdkRGBA(color);
    auto* colorButton = gtk_color_button_new_with_rgba(&initial);
    gtk_color_button_set_title(GTK_COLOR_BUTTON(colorButton), _("Text color"));
    gtk_color_chooser_set_use_alpha(GTK_COLOR_CHOOSER(colorButton), false);
    addRow(1, _("Text color"), colorButton);

    preview = gtk_drawing_area_new();
    gtk_widget_set_size_request(preview, 320, 76);
    gtk_grid_attach(grid, preview, 0, 2, 2, 1);
    g_signal_connect(preview, "draw", G_CALLBACK(+[](GtkWidget* w, cairo_t* cr, TextStyleDialog* self) -> gboolean {
                         self->drawPreview(w, cr);
                         return false;
                     }), this);
    // Only commit properties explicitly chosen by the user. A GTK fallback font must never replace
    // an imported or unavailable family when a user changes only the text color.
    g_signal_connect(fontButton, "font-set", G_CALLBACK(+[](GtkFontButton* button, TextStyleDialog* self) {
                         auto name = xoj::util::OwnedCString::assumeOwnership(
                                 gtk_font_chooser_get_font(GTK_FONT_CHOOSER(button)));
                         if (name) {
                             XojFont chosen(name.get());
                             if (!chosen.getName().empty() && chosen.getSize() > 0) {
                                 self->font = std::move(chosen);
                                 self->fontPicked = true;
                                 gtk_widget_queue_draw(self->preview);
                             }
                         }
                     }), this);
    g_signal_connect(colorButton, "color-set", G_CALLBACK(+[](GtkColorButton* button, TextStyleDialog* self) {
                         GdkRGBA rgba;
                         gtk_color_chooser_get_rgba(GTK_COLOR_CHOOSER(button), &rgba);
                         self->color = Util::GdkRGBA_to_rgb(rgba);
                         self->colorPicked = true;
                         gtk_widget_queue_draw(self->preview);
                     }), this);

    gtk_dialog_add_button(dialog, _("_Cancel"), GTK_RESPONSE_CANCEL);
    gtk_dialog_add_button(dialog, _("Apply"), GTK_RESPONSE_APPLY);
    gtk_dialog_set_default_response(dialog, GTK_RESPONSE_APPLY);
    g_signal_connect(dialog, "response", G_CALLBACK(+[](GtkDialog*, gint id, TextStyleDialog* self) {
                         self->respond(id);
                     }), this);
    gtk_widget_show_all(GTK_WIDGET(grid));
}

void TextStyleDialog::drawPreview(GtkWidget* widget, cairo_t* cr) const {
    const double paper = color.isLight() ? 0.15 : 0.98;
    cairo_set_source_rgb(cr, paper, paper, paper);
    cairo_paint(cr);
    auto* layout = pango_cairo_create_layout(cr);
    auto* desc = pango_font_description_from_string(font.getName().c_str());
    pango_font_description_set_absolute_size(desc, std::clamp(font.getSize(), 10.0, 38.0) * PANGO_SCALE);
    pango_layout_set_font_description(layout, desc);
    pango_font_description_free(desc);
    const auto sample = std::string("Aa  ") + _("Text") + "  123";
    pango_layout_set_text(layout, sample.c_str(), -1);
    int width, height;
    pango_layout_get_pixel_size(layout, &width, &height);
    cairo_move_to(cr, (gtk_widget_get_allocated_width(widget) - width) / 2.,
                  (gtk_widget_get_allocated_height(widget) - height) / 2.);
    Util::cairo_set_source_rgbi(cr, color);
    pango_cairo_show_layout(cr, layout);
    g_object_unref(layout);
}

void TextStyleDialog::respond(int response) {
    // gtk_window_close can emit a second response with GTK_RESPONSE_DELETE_EVENT.
    if (auto done = std::exchange(onComplete, {})) {
        const bool apply = response == GTK_RESPONSE_APPLY;
        done(apply && fontPicked ? &font : nullptr, apply && colorPicked ? std::optional(color) : std::nullopt);
    }
    if (response != GTK_RESPONSE_DELETE_EVENT) {
        gtk_window_close(window.get());
    }
}
