#include "ToolWidthDialog.h"

#include <algorithm>
#include <array>
#include <cmath>

#include "control/Control.h"
#include "control/ToolHandler.h"
#include "control/actions/ActionDatabase.h"
#include "control/zoom/ZoomControl.h"
#include "util/Color.h"
#include "util/i18n.h"
#include "view/StrokeView.h"

namespace {
constexpr double MIN_MM = 0.05;
constexpr double MAX_MM = 20.0;
constexpr int SAVE_ACTION = 1;
constexpr const char* SAVE_ACTION_NAME = "save-tablet-tool-action";
constexpr std::array<ToolType, 3> TOOLS = {TOOL_PEN, TOOL_HIGHLIGHTER, TOOL_ERASER};

const char* toolLabel(ToolType tool) {
    switch (tool) {
        case TOOL_PEN: return _("Pen");
        case TOOL_HIGHLIGHTER: return _("Highlighter");
        case TOOL_ERASER: return _("Eraser");
        case TOOL_LASER_POINTER_PEN: return _("Laser Pointer - Pen");
        case TOOL_LASER_POINTER_HIGHLIGHTER: return _("Laser Pointer - Highlighter");
        default: return "";
    }
}

const char* presetLabel(ToolSize size) {
    const std::array<const char*, 5> names = {_("Very Fine"), _("Fine"), _("Medium"), _("Thick"), _("Very Thick")};
    return names.at(static_cast<size_t>(size));
}

// Logarithmic travel gives the writing range as much room as a broad eraser.
double sliderPosition(double mm) { return std::log(mm / MIN_MM) / std::log(MAX_MM / MIN_MM); }

void attachLabel(GtkGrid* grid, const char* text, GtkWidget* control, int row) {
    auto* label = gtk_label_new_with_mnemonic(text);
    gtk_widget_set_halign(label, GTK_ALIGN_START);
    gtk_label_set_mnemonic_widget(GTK_LABEL(label), control);
    gtk_grid_attach(grid, label, 0, row, 1, 1);
    gtk_grid_attach(grid, control, 1, row, 1, 1);
}
}  // namespace

void ToolWidthDialog::attachPresetEditor(GtkWidget* button, Control* control, ToolSize size) {
    struct Trigger {
        Control* control;
        ToolSize size;
        guint pressedButton = 0;
    };
    auto* trigger = new Trigger{control, size};
    g_object_set_data_full(G_OBJECT(button), "xopp-width-trigger", trigger,
                           +[](gpointer data) { delete static_cast<Trigger*>(data); });
    gtk_widget_add_events(button, GDK_BUTTON_PRESS_MASK | GDK_BUTTON_RELEASE_MASK);
    g_signal_connect(button, "button-press-event",
                     G_CALLBACK(+[](GtkWidget*, GdkEventButton* event, Trigger* t) -> gboolean {
                         const bool contextClick = gdk_event_triggers_context_menu(reinterpret_cast<GdkEvent*>(event));
                         const bool controlClick = event->button == GDK_BUTTON_PRIMARY && (event->state & GDK_CONTROL_MASK);
                         if (event->type != GDK_BUTTON_PRESS || (!contextClick && !controlClick) ||
                             t->control->isToolbarCustomizationOpen()) {
                             return false;
                         }
                         auto* handler = t->control->getToolHandler();
                         if (handler->getPresetToolWidthMm(handler->getToolType(), t->size) <= 0) {
                             return false;
                         }
                         t->pressedButton = event->button;
                         return true;
                     }), trigger);
    g_signal_connect(button, "button-release-event",
                     G_CALLBACK(+[](GtkWidget* anchor, GdkEventButton* event, Trigger* t) -> gboolean {
                         if (event->button != t->pressedButton || !t->pressedButton) {
                             return false;
                         }
                         t->pressedButton = 0;
                         const auto type = t->control->getToolHandler()->getToolType();
                         if (!t->control->isToolbarCustomizationOpen() &&
                             t->control->getToolHandler()->getPresetToolWidthMm(type, t->size) > 0) {
                             auto* editor = new ToolWidthDialog(t->control, anchor, type, t->size);
                             g_object_set_data_full(G_OBJECT(editor->popover), "xopp-width-editor", editor,
                                                    +[](gpointer data) { delete static_cast<ToolWidthDialog*>(data); });
                         }
                         return true;
                     }), trigger);
    g_signal_connect(button, "query-tooltip",
                     G_CALLBACK(+[](GtkWidget*, int, int, gboolean, GtkTooltip* tip, Trigger* t) -> gboolean {
                         auto* handler = t->control->getToolHandler();
                         const double mm = handler->getPresetToolWidthMm(handler->getToolType(), t->size);
                         if (mm <= 0 || t->control->isToolbarCustomizationOpen()) {
                             return false;
                         }
                         char* text = g_strdup_printf(_("%s · %.2f mm\nRight-click or Ctrl-click to edit this preset."),
                                                     presetLabel(t->size), mm);
                         gtk_tooltip_set_text(tip, text);
                         g_free(text);
                         return true;
                     }), trigger);
}

ToolWidthDialog::ToolWidthDialog(Control* control, GtkWidget* anchor, ToolType type, ToolSize size):
        control(control), presetTool(type), presetSize(size) {
    popover = GTK_POPOVER(gtk_popover_new(anchor));
    // Place the editor toward the canvas, away from the monitor edge.
    auto* toolbar = gtk_widget_get_ancestor(anchor, GTK_TYPE_TOOLBAR);
    auto* top = gtk_widget_get_toplevel(anchor);
    int x = 0, y = 0;
    if (toolbar && gtk_widget_translate_coordinates(anchor, top, 0, 0, &x, &y)) {
        const bool vertical = gtk_orientable_get_orientation(GTK_ORIENTABLE(toolbar)) == GTK_ORIENTATION_VERTICAL;
        auto position = vertical ? (x > gtk_widget_get_allocated_width(top) / 2 ? GTK_POS_LEFT : GTK_POS_RIGHT) :
                                   (y > gtk_widget_get_allocated_height(top) / 2 ? GTK_POS_TOP : GTK_POS_BOTTOM);
        gtk_popover_set_position(popover, position);
    }

    auto* grid = GTK_GRID(gtk_grid_new());
    gtk_container_set_border_width(GTK_CONTAINER(grid), 12);
    gtk_grid_set_row_spacing(grid, 8);
    gtk_grid_set_column_spacing(grid, 10);
    gtk_container_add(GTK_CONTAINER(popover), GTK_WIDGET(grid));
    std::string title = std::string(toolLabel(type)) + " · " + presetLabel(size);
    auto* titleLabel = gtk_label_new(title.c_str());
    gtk_widget_set_halign(titleLabel, GTK_ALIGN_START);
    gtk_style_context_add_class(gtk_widget_get_style_context(titleLabel), "heading");
    gtk_grid_attach(grid, titleLabel, 0, 0, 2, 1);
    buildWidthControls(grid);

    presetError = gtk_label_new(_("Could not save this preset. Check that the Xournal++ settings folder is writable and try again."));
    gtk_label_set_line_wrap(GTK_LABEL(presetError), true);
    gtk_label_set_max_width_chars(GTK_LABEL(presetError), 36);
    gtk_label_set_xalign(GTK_LABEL(presetError), 0);
    gtk_style_context_add_class(gtk_widget_get_style_context(presetError), "error");
    gtk_widget_set_no_show_all(presetError, true);
    gtk_grid_attach(grid, presetError, 0, 5, 2, 1);
    auto* buttons = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_widget_set_halign(buttons, GTK_ALIGN_END);
    auto* cancel = gtk_button_new_with_mnemonic(_("_Cancel"));
    applyPreset = gtk_button_new_with_label(_("Save"));
    gtk_style_context_add_class(gtk_widget_get_style_context(applyPreset), "suggested-action");
    gtk_box_pack_start(GTK_BOX(buttons), cancel, false, false, 0);
    gtk_box_pack_start(GTK_BOX(buttons), applyPreset, false, false, 0);
    gtk_grid_attach(grid, buttons, 0, 6, 2, 1);

    g_signal_connect(cancel, "clicked", G_CALLBACK(+[](GtkButton*, ToolWidthDialog* self) {
                         gtk_popover_popdown(self->popover);
                     }), this);
    g_signal_connect(applyPreset, "clicked", G_CALLBACK(+[](GtkButton*, ToolWidthDialog* self) {
                         gtk_spin_button_update(self->number);
                         const double value = gtk_spin_button_get_value(self->number);
                         auto* tools = self->control->getToolHandler();
                         if (tools->setPresetToolWidthMm(self->presetTool, self->presetSize, value)) {
                             gtk_popover_popdown(self->popover);
                         } else {
                             gtk_widget_show(self->presetError);
                             gtk_widget_grab_focus(GTK_WIDGET(self->number));
                         }
                     }), this);
    g_signal_connect(number, "activate", G_CALLBACK(+[](GtkEntry*, ToolWidthDialog* self) {
                         if (gtk_widget_get_sensitive(self->applyPreset)) {
                             gtk_button_clicked(GTK_BUTTON(self->applyPreset));
                         }
                     }), this);
    g_signal_connect(popover, "closed", G_CALLBACK(+[](GtkPopover* pop, gpointer) { gtk_widget_destroy(GTK_WIDGET(pop)); }),
                     nullptr);

    showWidth(control->getToolHandler()->getPresetToolWidthMm(type, size));
    gtk_widget_show_all(GTK_WIDGET(grid));
    gtk_popover_popup(popover);
    gtk_widget_grab_focus(GTK_WIDGET(number));
    gtk_editable_select_region(GTK_EDITABLE(number), 0, -1);
}

ToolWidthDialog::ToolWidthDialog(Control* control): control(control) {
    window.reset(GTK_WINDOW(gtk_dialog_new()));
    auto* dialog = GTK_DIALOG(window.get());
    gtk_window_set_title(window.get(), _("Tool Width…"));
    gtk_window_set_resizable(window.get(), false);
    gtk_dialog_add_button(dialog, _("_Cancel"), GTK_RESPONSE_CANCEL);
    auto* actions = G_ACTION_GROUP(control->getGtkWindow());
    if (g_action_group_has_action(actions, SAVE_ACTION_NAME) &&
        g_action_group_get_action_enabled(actions, SAVE_ACTION_NAME)) {
        gtk_dialog_add_button(dialog, _("Save as Action…"), SAVE_ACTION);
    }
    gtk_dialog_add_button(dialog, _("Use Tool"), GTK_RESPONSE_APPLY);
    gtk_dialog_set_default_response(dialog, GTK_RESPONSE_APPLY);

    auto* grid = GTK_GRID(gtk_grid_new());
    gtk_container_set_border_width(GTK_CONTAINER(grid), 16);
    gtk_grid_set_row_spacing(grid, 10);
    gtk_grid_set_column_spacing(grid, 14);
    gtk_container_add(GTK_CONTAINER(gtk_dialog_get_content_area(dialog)), GTK_WIDGET(grid));

    toolChoice = GTK_COMBO_BOX_TEXT(gtk_combo_box_text_new());
    gtk_combo_box_text_append_text(toolChoice, _("Pen"));
    gtk_combo_box_text_append_text(toolChoice, _("Highlighter"));
    gtk_combo_box_text_append_text(toolChoice, _("Eraser"));
    auto current = control->getToolHandler()->getToolType();
    auto found = std::find(TOOLS.begin(), TOOLS.end(), current);
    const int activeIndex = found == TOOLS.end() ? 0 : static_cast<int>(found - TOOLS.begin());
    gtk_combo_box_set_active(GTK_COMBO_BOX(toolChoice), activeIndex);
    attachLabel(grid, _("_Tool"), GTK_WIDGET(toolChoice), 0);

    buildWidthControls(grid);
    g_signal_connect(toolChoice, "changed", G_CALLBACK(+[](GtkComboBox*, ToolWidthDialog* self) {
                         self->showWidth(self->control->getToolHandler()->getExactToolWidth(self->selectedTool()));
                     }), this);
    g_signal_connect(dialog, "response", G_CALLBACK(+[](GtkDialog*, gint id, ToolWidthDialog* self) {
                         self->respond(id);
                     }), this);
    showWidth(control->getToolHandler()->getExactToolWidth(selectedTool()));
    gtk_widget_show_all(GTK_WIDGET(grid));
    gtk_widget_grab_focus(GTK_WIDGET(number));
    gtk_editable_select_region(GTK_EDITABLE(number), 0, -1);
}

void ToolWidthDialog::buildWidthControls(GtkGrid* grid) {
    number = GTK_SPIN_BUTTON(gtk_spin_button_new_with_range(MIN_MM, MAX_MM, 0.01));
    gtk_spin_button_set_digits(number, 2);
    gtk_spin_button_set_increments(number, 0.01, 0.10);
    gtk_entry_set_activates_default(GTK_ENTRY(number), !popover);
    attachLabel(grid, _("Width (0.05–20 mm)"), GTK_WIDGET(number), 1);

    slider = GTK_RANGE(gtk_scale_new_with_range(GTK_ORIENTATION_HORIZONTAL, 0.0, 1.0, 0.002));
    gtk_scale_set_draw_value(GTK_SCALE(slider), false);
    gtk_scale_set_digits(GTK_SCALE(slider), 4);
    gtk_widget_set_size_request(GTK_WIDGET(slider), popover ? 250 : 340, -1);
    for (auto mark: {0.1, 0.5, 1.0, 5.0, 20.0}) {
        char label[G_ASCII_DTOSTR_BUF_SIZE];
        g_ascii_formatd(label, sizeof(label), "%g", mark);
        gtk_scale_add_mark(GTK_SCALE(slider), sliderPosition(mark), GTK_POS_BOTTOM, label);
    }
    gtk_grid_attach(grid, GTK_WIDGET(slider), 0, 2, 2, 1);

    auto* previewLabel = gtk_label_new(_("Width preview at 100% zoom"));
    gtk_widget_set_halign(previewLabel, GTK_ALIGN_START);
    gtk_style_context_add_class(gtk_widget_get_style_context(previewLabel), "dim-label");
    gtk_grid_attach(grid, previewLabel, 0, 3, 2, 1);
    preview = gtk_drawing_area_new();
    gtk_widget_set_size_request(preview, -1, popover ? 64 : 84);
    gtk_grid_attach(grid, preview, 0, 4, 2, 1);

    g_signal_connect(number, "value-changed", G_CALLBACK(+[](GtkSpinButton* spin, ToolWidthDialog* self) {
                         self->showWidth(gtk_spin_button_get_value(spin));
                     }), this);
    g_signal_connect(number, "changed", G_CALLBACK(+[](GtkEditable*, ToolWidthDialog* self) {
                         self->numberEdited();
                     }), this);
    g_signal_connect(slider, "value-changed", G_CALLBACK(+[](GtkRange* range, ToolWidthDialog* self) {
                         self->showWidth(MIN_MM * std::pow(MAX_MM / MIN_MM, gtk_range_get_value(range)));
                     }), this);
    g_signal_connect(preview, "draw", G_CALLBACK(+[](GtkWidget* w, cairo_t* cr, ToolWidthDialog* self) -> gboolean {
                         self->drawPreview(w, cr);
                         return false;
                     }), this);
}

ToolType ToolWidthDialog::selectedTool() const {
    return popover ? presetTool : TOOLS[gtk_combo_box_get_active(GTK_COMBO_BOX(toolChoice))];
}

void ToolWidthDialog::setInputValid(bool valid) {
    if (popover) {
        gtk_widget_set_sensitive(applyPreset, valid);
    } else {
        gtk_dialog_set_response_sensitive(GTK_DIALOG(window.get()), GTK_RESPONSE_APPLY, valid);
        gtk_dialog_set_response_sensitive(GTK_DIALOG(window.get()), SAVE_ACTION, valid);
    }
}

void ToolWidthDialog::showWidth(double mm) {
    if (syncing) {
        return;
    }
    syncing = true;
    mm = std::clamp(std::round(mm * 100.0) / 100.0, MIN_MM, MAX_MM);
    gtk_spin_button_set_value(number, mm);
    previewMm = mm;
    gtk_range_set_value(slider, sliderPosition(mm));
    setInputValid(true);
    gtk_widget_queue_draw(preview);
    syncing = false;
}

void ToolWidthDialog::numberEdited() {
    if (syncing) {
        return;
    }
    const char* text = gtk_entry_get_text(GTK_ENTRY(number));
    char* end = nullptr;
    const double mm = g_strtod(text, &end);
    const bool valid = end != text && *end == '\0' && std::isfinite(mm) && mm >= MIN_MM && mm <= MAX_MM;
    setInputValid(valid);
    if (valid) {
        // Preserve the editable text and caret while keeping the slider and sample live.
        syncing = true;
        previewMm = mm;
        gtk_range_set_value(slider, sliderPosition(mm));
        gtk_widget_queue_draw(preview);
        syncing = false;
    }
}

void ToolWidthDialog::respond(int response) {
    if (response == GTK_RESPONSE_DELETE_EVENT) {
        return;  // PopupWindowWrapper owns the window close event.
    }
    if (response == GTK_RESPONSE_APPLY || response == SAVE_ACTION) {
        gtk_spin_button_update(number);
        const auto type = selectedTool();
        if (control->getToolHandler()->getToolType() != type) {
            control->getActionDatabase()->fireActivateAction(Action::SELECT_TOOL, type);
        }
        control->getToolHandler()->setExactToolWidth(type, gtk_spin_button_get_value(number));
    }
    // gtk_window_close can destroy this C++ object; keep only the main window for the subsequent action.
    auto* parent = control->getGtkWindow();
    gtk_window_close(window.get());
    if (response == SAVE_ACTION) {
        g_action_group_activate_action(G_ACTION_GROUP(parent), SAVE_ACTION_NAME, nullptr);
    }
}

void ToolWidthDialog::drawPreview(GtkWidget* widget, cairo_t* cr) const {
    const double width = gtk_widget_get_allocated_width(widget);
    const double height = gtk_widget_get_allocated_height(widget);
    const double diameter = previewMm * Tool::pointsPerMm * control->getZoomControl()->getZoom100Value();

    cairo_set_source_rgb(cr, 1.0, 1.0, 1.0);
    cairo_paint(cr);
    cairo_set_source_rgb(cr, 0.83, 0.87, 0.9);
    cairo_set_line_width(cr, 1.0);
    for (double y = 8.5; y < height; y += 16.0) {
        cairo_move_to(cr, 0, y);
        cairo_line_to(cr, width, y);
    }
    cairo_stroke(cr);

    const auto type = selectedTool();
    if (type == TOOL_ERASER) {
        // Show the erased area as a clean gap across the ruled paper.
        cairo_set_source_rgb(cr, 1.0, 1.0, 1.0);
        cairo_arc(cr, width / 2, height / 2, diameter / 2, 0, 2 * G_PI);
        cairo_fill_preserve(cr);
        cairo_set_source_rgb(cr, 0.38, 0.40, 0.44);
        cairo_set_line_width(cr, 1.0);
        cairo_stroke(cr);
        return;
    }
    const auto& tool = control->getToolHandler()->getTool(type);
    const bool marker = type == TOOL_HIGHLIGHTER || type == TOOL_LASER_POINTER_HIGHLIGHTER;
    const double opacity =
            marker ? (tool.getFill() ? tool.getFillAlpha() / 255.0 : xoj::view::StrokeView::OPACITY_HIGHLIGHTER) : 1.0;
    cairo_set_operator(cr, marker ? CAIRO_OPERATOR_MULTIPLY : CAIRO_OPERATOR_OVER);
    Util::cairo_set_source_rgbi(cr, tool.getColor(), opacity);
    cairo_set_line_width(cr, diameter);
    cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND);
    cairo_move_to(cr, width * 0.18, height / 2);
    cairo_line_to(cr, width * 0.82, height / 2);
    cairo_stroke(cr);
}
