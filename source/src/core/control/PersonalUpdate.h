#pragma once

#ifdef _WIN32
#include <gtk/gtk.h>

namespace xoj::personal {
// Called on the GTK thread after the primary window has been shown.
void scheduleUpdateCheck(GtkWindow* window) noexcept;
}
#endif
