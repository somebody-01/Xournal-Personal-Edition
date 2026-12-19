#pragma once

#include <gtk/gtk.h>

#include "control/ToolEnums.h"
#include "util/raii/GtkWindowUPtr.h"

class Control;

class ToolWidthDialog {
public:
    explicit ToolWidthDialog(Control* control);
    GtkWindow* getWindow() const { return window.get(); }
    static void attachPresetEditor(GtkWidget* button, Control* control, ToolSize size);

private:
    ToolWidthDialog(Control* control, GtkWidget* anchor, ToolType type, ToolSize size);
    void buildWidthControls(GtkGrid* grid);
    void setInputValid(bool valid);
    ToolType selectedTool() const;
    void showWidth(double mm);
    void numberEdited();
    void respond(int response);
    void drawPreview(GtkWidget* widget, cairo_t* cr) const;

    Control* control;
    xoj::util::GtkWindowUPtr window;
    GtkComboBoxText* toolChoice = nullptr;
    GtkPopover* popover = nullptr;
    GtkWidget* applyPreset = nullptr;
    GtkWidget* presetError = nullptr;
    ToolType presetTool = TOOL_NONE;
    ToolSize presetSize = TOOL_SIZE_NONE;
    GtkSpinButton* number;
    GtkRange* slider;
    GtkWidget* preview;
    bool syncing = false;
    double previewMm = 0.5;
};
