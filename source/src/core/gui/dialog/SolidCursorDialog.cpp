#include "SolidCursorDialog.h"

#include <cmath>

#include "control/Control.h"
#include "control/ToolHandler.h"
#include "control/actions/ActionDatabase.h"
#include "control/settings/Settings.h"
#include "gui/XournalppCursor.h"
#include "util/Color.h"
#include "util/i18n.h"

namespace {
constexpr int APPLY_AND_WRITE = 1;

GtkRange* addScale(GtkGrid* grid, int row, const char* title, const char* name, double min, double max,
                   double step, double value, const char* unit) {
    auto* scale = gtk_scale_new_with_range(GTK_ORIENTATION_HORIZONTAL, min, max, step);
    gtk_widget_set_name(scale, name);
    gtk_widget_set_hexpand(scale, true);
    gtk_widget_set_size_request(scale, 255, -1);
    gtk_scale_set_digits(GTK_SCALE(scale), 0);
    gtk_scale_set_value_pos(GTK_SCALE(scale), GTK_POS_RIGHT);
    g_signal_connect(scale, "format-value", G_CALLBACK(+[](GtkScale*, double v, gpointer suffix) -> gchar* {
                         return g_strdup_printf("%.0f%s", v, static_cast<const char*>(suffix));
                     }), const_cast<char*>(unit));
    gtk_range_set_value(GTK_RANGE(scale), value);
    auto* label = gtk_label_new(title);
    gtk_label_set_mnemonic_widget(GTK_LABEL(label), scale);
    gtk_widget_set_halign(label, GTK_ALIGN_START);
    gtk_grid_attach(grid, label, 0, row, 1, 1);
    gtk_grid_attach(grid, scale, 1, row, 1, 1);
    return GTK_RANGE(scale);
}
}

SolidCursorDialog::SolidCursorDialog(Control* control): control(control), window(GTK_WINDOW(gtk_dialog_new())) {
    auto* dialog = GTK_DIALOG(window.get());
    gtk_window_set_title(window.get(), _("Solid pen cursor"));
    auto* settings = control->getSettings();
    const bool hasHighlight = settings->isHighlightPosition() && settings->getCursorHighlightRadius() > 0;
    GdkRGBA initial;
    if (hasHighlight) {
        initial = Util::argb_to_GdkRGBA(settings->getCursorHighlightColor());
    } else {
        gdk_rgba_parse(&initial, "#2878d7");
    }
    auto* grid = GTK_GRID(gtk_grid_new());
    gtk_container_set_border_width(GTK_CONTAINER(grid), 16);
    gtk_grid_set_row_spacing(grid, 10);
    gtk_grid_set_column_spacing(grid, 12);
    gtk_container_add(GTK_CONTAINER(gtk_dialog_get_content_area(dialog)), GTK_WIDGET(grid));
    diameter = addScale(grid, 0, _("Dot diameter"), "cursor-diameter", 2, 60, 2,
                        hasHighlight ? 2 * settings->getCursorHighlightRadius() : 8, " px");
    opacity = addScale(grid, 1, _("Opacity"), "cursor-opacity", 0, 100, 1, std::round(initial.alpha * 100), "%");
    initial.alpha = 1;
    chooser = GTK_COLOR_CHOOSER(gtk_color_button_new_with_rgba(&initial));
    gtk_color_chooser_set_use_alpha(chooser, false);
    auto* colorLabel = gtk_label_new(_("Dot color"));
    gtk_widget_set_halign(colorLabel, GTK_ALIGN_START);
    gtk_grid_attach(grid, colorLabel, 0, 2, 1, 1);
    gtk_grid_attach(grid, GTK_WIDGET(chooser), 1, 2, 1, 1);
    auto* preview = gtk_drawing_area_new();
    gtk_widget_set_size_request(preview, -1, 84);
    gtk_grid_attach(grid, preview, 0, 3, 2, 1);
    g_signal_connect(preview, "draw", G_CALLBACK(+[](GtkWidget* w, cairo_t* cr, SolidCursorDialog* self) -> gboolean {
                         self->draw(w, cr);
                         return false;
                     }), this);
    g_signal_connect_swapped(diameter, "value-changed", G_CALLBACK(gtk_widget_queue_draw), preview);
    g_signal_connect_swapped(opacity, "value-changed", G_CALLBACK(gtk_widget_queue_draw), preview);
    g_signal_connect_swapped(chooser, "color-set", G_CALLBACK(gtk_widget_queue_draw), preview);

    const auto tool = control->getToolHandler()->getToolType();
    const bool writing = tool == TOOL_PEN || tool == TOOL_HIGHLIGHTER;
    gtk_dialog_add_button(dialog, _("_Cancel"), GTK_RESPONSE_CANCEL);
    gtk_dialog_add_button(dialog, writing ? _("Apply") : _("Apply cursor only"), GTK_RESPONSE_APPLY);
    if (!writing) {
        auto* hint = gtk_label_new(tool == TOOL_LASER_POINTER_PEN || tool == TOOL_LASER_POINTER_HIGHLIGHTER ?
                                           _("Laser ink disappears after you lift the pen.") :
                                           _("To write with the ordinary pen, choose “Apply and write with pen”."));
        gtk_widget_set_halign(hint, GTK_ALIGN_START);
        gtk_grid_attach(grid, hint, 0, 4, 2, 1);
        gtk_dialog_add_button(dialog, _("Apply and write with pen"), APPLY_AND_WRITE);
    }
    gtk_dialog_set_default_response(dialog, writing ? GTK_RESPONSE_APPLY : APPLY_AND_WRITE);
    g_signal_connect(dialog, "response", G_CALLBACK(+[](GtkDialog*, gint id, SolidCursorDialog* self) {
                         self->respond(id);
                     }), this);
    gtk_widget_show_all(GTK_WIDGET(grid));
}

GdkRGBA SolidCursorDialog::color() const {
    GdkRGBA result;
    gtk_color_chooser_get_rgba(chooser, &result);
    result.alpha = gtk_range_get_value(opacity) / 100.0;
    return result;
}

void SolidCursorDialog::draw(GtkWidget* widget, cairo_t* cr) const {
    const auto width = gtk_widget_get_allocated_width(widget);
    const auto height = gtk_widget_get_allocated_height(widget);
    const auto rgba = color();
    for (int side = 0; side < 2; ++side) {
        const double paper = side ? 0.17 : 0.97;
        cairo_set_source_rgb(cr, paper, paper, paper);
        cairo_rectangle(cr, side * width / 2., 0, width / 2. + 1, height);
        cairo_fill(cr);
        gdk_cairo_set_source_rgba(cr, &rgba);
        cairo_arc(cr, (side + 0.5) * width / 2., height / 2., gtk_range_get_value(diameter) / 2., 0, 2 * G_PI);
        cairo_fill(cr);
    }
}

void SolidCursorDialog::respond(int response) {
    if (response == GTK_RESPONSE_DELETE_EVENT) {
        return;
    }
    if (response == GTK_RESPONSE_APPLY || response == APPLY_AND_WRITE) {
        auto* settings = control->getSettings();
        settings->transactionStart();
        settings->setStylusCursorType(STYLUS_CURSOR_NONE);
        settings->setHighlightPosition(true);
        settings->setCursorHighlightRadius(gtk_range_get_value(diameter) / 2.);
        settings->setCursorHighlightBorderWidth(0);
        settings->setCursorHighlightColor(Util::GdkRGBA_to_argb(color()));
        settings->transactionEnd();
        control->getActionDatabase()->setActionState(Action::POSITION_HIGHLIGHTING, true);
        if (response == APPLY_AND_WRITE) {
            control->getActionDatabase()->fireActivateAction(Action::SELECT_TOOL, TOOL_PEN);
        }
        control->getCursor()->refreshAppearance();
    }
    gtk_window_close(window.get());
}
