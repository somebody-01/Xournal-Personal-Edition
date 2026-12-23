#include "AboutDialog.h"

#include <gtk/gtk.h>

#include "gui/Builder.h"
#include "util/PlaceholderString.h"  // for PlaceholderString
#include "util/gtk4_helper.h"        // for gtk_box_append
#include "util/i18n.h"               // for _

#include "config-git.h"  // for GIT_COMMIT_ID
#include "config.h"      // for PROJECT_HOMEPAGE_URL, PROJECT_VERSION

class GladeSearchpath;

constexpr auto UI_FILE = "about.glade";
constexpr auto UI_DIALOG_NAME = "aboutDialog";

static GtkWindow* constructWindow(GladeSearchpath* gladeSearchPath) {
    Builder builder(gladeSearchPath, UI_FILE);
    GtkWindow* window = GTK_WINDOW(builder.get(UI_DIALOG_NAME));
    gtk_window_set_title(window, (std::string(_("About")) + " Xournal++ Personal").c_str());

    auto insertPropertyKey = [](GtkGrid* grid, std::string&& str, gint top) {
        auto widget = gtk_label_new(nullptr);
        gtk_label_set_markup(GTK_LABEL(widget), str.insert(0, "<b>").append("</b>").c_str());
        gtk_widget_set_halign(widget, GtkAlign::GTK_ALIGN_START);
        gtk_grid_attach(grid, widget, 0, top, 1, 1);
    };

    auto insertPropertyValue = [](GtkGrid* grid, std::string const& str, gint top) {
        auto widget = gtk_label_new(str.c_str());
        gtk_widget_set_halign(widget, GtkAlign::GTK_ALIGN_START);
        gtk_grid_attach(grid, widget, 1, top, 1, 1);
    };

    auto infoGrid = GTK_GRID(builder.get("versionInfoGrid"));

    insertPropertyKey(infoGrid, _("Version"), 0);
    insertPropertyValue(infoGrid, std::string("v") + PROJECT_VERSION, 0);

    insertPropertyKey(infoGrid, _("Built on"), 1);
    insertPropertyValue(infoGrid, __DATE__ ", " __TIME__, 1);

    insertPropertyKey(infoGrid, _("GTK Version"), 2);
    auto gtkVersion =
            FS(FORMAT_STR("{1}.{2}.{3}") % gtk_get_major_version() % gtk_get_minor_version() % gtk_get_micro_version());
    insertPropertyValue(infoGrid, gtkVersion, 2);

    auto const gitCommitId = std::string{GIT_COMMIT_ID};
    if (!gitCommitId.empty()) {
        insertPropertyKey(infoGrid, _("Git commit"), 3);
        insertPropertyValue(infoGrid, gitCommitId.c_str(), 3);
    }

    gtk_box_append(GTK_BOX(builder.get("vboxRepo")),
                   gtk_link_button_new_with_label(PROJECT_HOMEPAGE_URL, "Xournal++ Personal · GitHub"));

    const auto creditsLabel = std::string(_("Authors")) + " · " + _("License");
    gtk_expander_set_label(GTK_EXPANDER(builder.get("credits")), creditsLabel.c_str());
    auto* credits = GTK_BOX(builder.get("creditsBox"));
    const auto source = std::string(PROJECT_HOMEPAGE_URL) + "/blob/main/source/";
    gtk_box_append(credits, gtk_link_button_new_with_label((source + "AUTHORS").c_str(),
                                                           _("See the full list of contributors")));
    gtk_box_append(credits, gtk_link_button_new_with_label((source + "LICENSE").c_str(), _("GNU GPLv2 or later")));

    g_signal_connect_swapped(GTK_BUTTON(builder.get("closebutton")), "clicked", G_CALLBACK(gtk_window_close), window);

#if GTK_MAJOR_VERSION == 3
    // Widgets are visible by default in gtk4
    gtk_widget_show_all(builder.get("dialog-main-box"));
#endif
    return window;
}

xoj::popup::AboutDialog::AboutDialog(GladeSearchpath* gladeSearchPath): window(constructWindow(gladeSearchPath)) {}

xoj::popup::AboutDialog::~AboutDialog() = default;
