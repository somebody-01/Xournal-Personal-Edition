// SPDX-License-Identifier: GPL-2.0-or-later
#include <algorithm>

#include "dialog/GtkTest.h"

#include "gui/scroll/ScrollHandling.h"

#if defined(GDK_WINDOWING_WIN32) && GTK_MAJOR_VERSION == 3
namespace {
// A GtkRange receives motion through a separate input-only window.
GdkWindow* motionWindow(GtkWidget* widget) {
    auto* window = gtk_widget_get_window(widget);
    if (gtk_widget_get_has_window(widget)) {
        return window;
    }
    for (auto* child = gdk_window_peek_children(window); child; child = child->next) {
        gpointer owner = nullptr;
        gdk_window_get_user_data(GDK_WINDOW(child->data), &owner);
        if (owner == widget) {
            return GDK_WINDOW(child->data);
        }
    }
    return nullptr;
}

// Dispatch through GTK's capture phase, which is where GtkScrolledWindow
// decides whether to expand its indicators. No system pointer is moved.
void motion(GtkWidget* widget, GdkInputSource source, guint state) {
    auto* window = motionWindow(widget);
    ASSERT_NE(window, nullptr);
    auto* display = gtk_widget_get_display(widget);
    auto* seat = gdk_display_get_default_seat(display);
    auto* pointer = gdk_seat_get_pointer(seat);
    auto* device = GDK_DEVICE(g_object_new(G_OBJECT_TYPE(pointer), "display", display, "seat", seat, "name",
                                          "Test", "type", GDK_DEVICE_TYPE_SLAVE, "input-source", source, nullptr));
    auto* event = gdk_event_new(GDK_MOTION_NOTIFY);
    event->motion.window = GDK_WINDOW(g_object_ref(window));
    event->motion.x = std::min(100, gdk_window_get_width(window) / 2);
    event->motion.y = std::min(100, gdk_window_get_height(window) / 2);
    event->motion.state = state;
    gdk_event_set_device(event, pointer);
    gdk_event_set_source_device(event, device);
    gtk_main_do_event(event);
    gdk_event_free(event);
    g_object_unref(device);
}

bool hovering(GtkWidget* bar) { return gtk_style_context_has_class(gtk_widget_get_style_context(bar), "hovering"); }

class TabletScrollbarTest: public GtkTest {
    void runTest(GtkApplication*) override {
        auto* window = gtk_offscreen_window_new();
        auto* sw = GTK_SCROLLED_WINDOW(gtk_scrolled_window_new(nullptr, nullptr));
        auto* viewport = gtk_viewport_new(nullptr, nullptr);
        auto* canvas = gtk_drawing_area_new();
        gtk_widget_add_events(canvas, GDK_POINTER_MOTION_MASK | GDK_LEAVE_NOTIFY_MASK);
        gtk_window_set_default_size(GTK_WINDOW(window), 400, 300);
        gtk_widget_set_size_request(canvas, 800, 600);
        gtk_container_add(GTK_CONTAINER(window), GTK_WIDGET(sw));
        gtk_container_add(GTK_CONTAINER(sw), viewport);
        gtk_container_add(GTK_CONTAINER(viewport), canvas);
        gtk_widget_show_all(window);
        auto* horizontal = gtk_scrolled_window_get_hscrollbar(sw);
        auto* vertical = gtk_scrolled_window_get_vscrollbar(sw);
        if (!gtk_style_context_has_class(gtk_widget_get_style_context(vertical), "overlay-indicator")) {
            gtk_widget_destroy(window);
            GTEST_SKIP() << "GTK overlay scrolling is disabled in this environment";
        }
        ScrollHandling scrolling(sw);
        scrolling.init(canvas, nullptr);
        int motions = 0;
        g_signal_connect(canvas, "motion-notify-event", G_CALLBACK(+[](GtkWidget*, GdkEventMotion*, gpointer data) {
                             ++*static_cast<int*>(data);
                             return GDK_EVENT_STOP;
                         }), &motions);
        g_signal_connect(canvas, "leave-notify-event", G_CALLBACK(+[](GtkWidget*, GdkEventCrossing*, gpointer) {
                             ADD_FAILURE() << "Tablet hover sent a leave to the canvas";
                             return GDK_EVENT_PROPAGATE;
                         }), nullptr);
        auto* x = scrolling.getHorizontal();
        auto* y = scrolling.getVertical();
        gtk_adjustment_set_value(x, 25);
        gtk_adjustment_set_value(y, 30);
        gtk_test_widget_wait_for_draw(window);
        const auto width = gtk_adjustment_get_page_size(x);
        const auto height = gtk_adjustment_get_page_size(y);
        const int verticalWidth = gtk_widget_get_allocated_width(vertical);
        const int horizontalHeight = gtk_widget_get_allocated_height(horizontal);
        for (auto source: {GDK_SOURCE_MOUSE, GDK_SOURCE_PEN, GDK_SOURCE_ERASER}) {
            SCOPED_TRACE(source);
            for (guint state: {0u, guint(GDK_BUTTON1_MASK), 0u}) {
                SCOPED_TRACE(state);
                motion(canvas, source, state);
                gtk_test_widget_wait_for_draw(window);
                EXPECT_FALSE(hovering(horizontal));
                EXPECT_FALSE(hovering(vertical));
                EXPECT_EQ(gtk_widget_get_allocated_width(vertical), verticalWidth);
                EXPECT_EQ(gtk_widget_get_allocated_height(horizontal), horizontalHeight);
                EXPECT_EQ(gtk_adjustment_get_value(x), 25);
                EXPECT_EQ(gtk_adjustment_get_value(y), 30);
                EXPECT_EQ(gtk_adjustment_get_page_size(x), width);
                EXPECT_EQ(gtk_adjustment_get_page_size(y), height);
            }
        }
        EXPECT_EQ(motions, 9);
        // A direct hover must still work immediately after leaving the page.
        EXPECT_TRUE(gtk_scrolled_window_get_overlay_scrolling(sw));
        motion(vertical, GDK_SOURCE_MOUSE, 0);
        EXPECT_TRUE(hovering(vertical));
        EXPECT_FALSE(hovering(horizontal));
        motion(canvas, GDK_SOURCE_PEN, 0);
        EXPECT_FALSE(hovering(vertical));
        motion(horizontal, GDK_SOURCE_PEN, 0);
        EXPECT_TRUE(hovering(horizontal));
        motion(canvas, GDK_SOURCE_PEN, 0);
        EXPECT_FALSE(hovering(horizontal));

        gtk_scrolled_window_set_overlay_scrolling(sw, false);
        motion(canvas, GDK_SOURCE_PEN, 0);
        EXPECT_FALSE(gtk_scrolled_window_get_overlay_scrolling(sw));
        gtk_widget_destroy(window);
    }
};
TEST_F(TabletScrollbarTest, CanvasMotionDoesNotExpandEitherOverlay) {}
}  // namespace
#endif
