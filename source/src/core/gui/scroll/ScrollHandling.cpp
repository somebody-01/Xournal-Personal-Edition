// MinGW defaults to Windows 7 and hides the Windows 8 pointer API.
#if defined(_WIN32) && (!defined(WINVER) || WINVER < 0x0602)
#undef WINVER
#define WINVER 0x0602
#endif

#include "ScrollHandling.h"

#include "gui/Layout.h"

#if defined(GDK_WINDOWING_WIN32) && GTK_MAJOR_VERSION == 3
#include <gdk/gdkwin32.h>
#include <windowsx.h>

namespace {
// GTK 3 expands both overlay scrollbars on pen hover, even in the middle
// of the page, and collapses them on the next motion with the tip down.
// Clear that hover before painting. Notify only the scroller so GTK resets
// its own indicator state and timers without sending a leave to the canvas.
void clearTabletIndicatorHover(GtkWidget*, GdkEvent* event, GtkScrolledWindow* scroller) {
    if (event->type != GDK_MOTION_NOTIFY ||
        (event->motion.state & (GDK_BUTTON1_MASK | GDK_BUTTON2_MASK | GDK_BUTTON3_MASK))) {
        return;
    }
    auto* device = gdk_event_get_source_device(event);
    if (!device) {
        return;
    }
    const auto source = gdk_device_get_source(device);
    if (source != GDK_SOURCE_PEN && source != GDK_SOURCE_ERASER) {
        return;
    }
    auto* window = gtk_widget_get_window(GTK_WIDGET(scroller));
    if (!window || !gtk_scrolled_window_get_overlay_scrolling(scroller)) {
        return;
    }
    // GTK can also disable overlays globally. Only undo the dual hover.
    const auto hovering = [](GtkWidget* bar) {
        return gtk_style_context_has_class(gtk_widget_get_style_context(bar), "hovering");
    };
    if (!hovering(gtk_scrolled_window_get_hscrollbar(scroller)) ||
        !hovering(gtk_scrolled_window_get_vscrollbar(scroller))) {
        return;
    }

    auto* leave = gdk_event_new(GDK_LEAVE_NOTIFY);
    leave->crossing.window = GDK_WINDOW(g_object_ref(window));
    leave->crossing.send_event = true;
    leave->crossing.time = event->motion.time;
    leave->crossing.detail = GDK_NOTIFY_NONLINEAR;
    gdk_event_set_device(leave, gdk_event_get_device(event));
    gdk_event_set_source_device(leave, device);
    gboolean handled = false;
    g_signal_emit_by_name(scroller, "leave-notify-event", leave, &handled);
    gdk_event_free(leave);
}

struct NotebookWheelTarget {
    GtkWidget* viewport;
    UINT32 syncedPen = 0;
};

struct NotebookPoint {
    int x, y;
    int rootX, rootY;
};

// Use Windows hit testing as well as the GTK viewport bounds. In particular,
// toolbars and other windows covering the notebook must keep their own input.
bool notebookPoint(GtkWidget* viewport, HWND receiver, POINT pt, NotebookPoint& out) {
    if (!gtk_widget_get_mapped(viewport) || !gtk_widget_is_sensitive(viewport) || gtk_grab_get_current()) {
        return false;
    }
    auto* top = gtk_widget_get_toplevel(viewport);
    auto* topWindow = gtk_widget_get_window(top);
    auto hwnd = static_cast<HWND>(GDK_WINDOW_HWND(topWindow));
    if (GetAncestor(receiver, GA_ROOT) != hwnd || GetAncestor(WindowFromPoint(pt), GA_ROOT) != hwnd ||
        !ScreenToClient(hwnd, &pt)) {
        return false;
    }
    const int scale = gdk_window_get_scale_factor(topWindow);
    const int clientX = pt.x / scale;
    const int clientY = pt.y / scale;
    if (!gtk_widget_translate_coordinates(top, viewport, clientX, clientY, &out.x, &out.y) || out.x < 0 || out.y < 0 ||
        out.x >= gtk_widget_get_allocated_width(viewport) || out.y >= gtk_widget_get_allocated_height(viewport)) {
        return false;
    }
    gdk_window_get_root_coords(topWindow, clientX, clientY, &out.rootX, &out.rootY);
    return true;
}

// GTK's WinPointer backend can move the pen without moving the system mouse
// cursor. Windows then sends the tablet dial's mouse wheel to the previous app,
// before our wheel filter can see it. Repair that mismatch once per pen entry.
void syncHoverTarget(NotebookWheelTarget& target, const MSG& msg) {
    const auto id = GET_POINTERID_WPARAM(msg.wParam);
    if (msg.message == WM_POINTERLEAVE || msg.message == WM_POINTERENTER || IS_POINTER_CANCELED_WPARAM(msg.wParam)) {
        if (target.syncedPen == id) {
            target.syncedPen = 0;
        }
    }
    if (msg.message == WM_POINTERLEAVE || target.syncedPen == id || !IS_POINTER_PRIMARY_WPARAM(msg.wParam) ||
        !IS_POINTER_INRANGE_WPARAM(msg.wParam) || IS_POINTER_INCONTACT_WPARAM(msg.wParam) ||
        IS_POINTER_CANCELED_WPARAM(msg.wParam)) {
        return;
    }
    POINTER_INFO pen{};
    constexpr auto busy = POINTER_FLAG_INCONTACT | POINTER_FLAG_CANCELED | POINTER_FLAG_FIRSTBUTTON |
                          POINTER_FLAG_SECONDBUTTON | POINTER_FLAG_THIRDBUTTON | POINTER_FLAG_FOURTHBUTTON |
                          POINTER_FLAG_FIFTHBUTTON;
    if (!GetPointerInfo(id, &pen) || pen.pointerType != PT_PEN || (pen.pointerFlags & busy) || GetCapture() ||
        GetAsyncKeyState(VK_LBUTTON) < 0 || GetAsyncKeyState(VK_MBUTTON) < 0 || GetAsyncKeyState(VK_RBUTTON) < 0) {
        return;
    }
    NotebookPoint point;
    POINT mouse;
    if (!notebookPoint(target.viewport, msg.hwnd, pen.ptPixelLocation, point) || !GetCursorPos(&mouse)) {
        return;
    }
    if (notebookPoint(target.viewport, msg.hwnd, mouse, point) ||
        SetCursorPos(pen.ptPixelLocation.x, pen.ptPixelLocation.y)) {
        target.syncedPen = id;
    }
}

// With a pen in proximity GTK can suppress WM_MOUSEMOVE, leaving its mouse
// crossing state on another window. Route a wheel over the notebook using the
// message's screen point without changing focus.
GdkFilterReturn routeNotebookWheel(GdkXEvent* native, GdkEvent*, gpointer data) {
    const auto& msg = *static_cast<const MSG*>(native);
    auto& target = *static_cast<NotebookWheelTarget*>(data);
    if (msg.message == WM_POINTERENTER || msg.message == WM_POINTERUPDATE || msg.message == WM_POINTERLEAVE) {
        syncHoverTarget(target, msg);
        return GDK_FILTER_CONTINUE;
    }
    const bool pointer = msg.message == WM_POINTERWHEEL || msg.message == WM_POINTERHWHEEL;
    if (!pointer && msg.message != WM_MOUSEWHEEL && msg.message != WM_MOUSEHWHEEL) {
        return GDK_FILTER_CONTINUE;
    }
    const double delta = static_cast<double>(GET_WHEEL_DELTA_WPARAM(msg.wParam)) / WHEEL_DELTA;
    if (delta == 0) {
        return GDK_FILTER_CONTINUE;
    }

    auto* viewport = target.viewport;
    NotebookPoint point;
    if (!notebookPoint(viewport, msg.hwnd, {GET_X_LPARAM(msg.lParam), GET_Y_LPARAM(msg.lParam)}, point)) {
        return GDK_FILTER_CONTINUE;
    }

    // The low word of WM_POINTER* is a pointer ID, not a set of MK_* flags.
    const bool ctrl = pointer ? GetKeyState(VK_CONTROL) < 0 : (msg.wParam & MK_CONTROL) != 0;
    const bool shift = pointer ? GetKeyState(VK_SHIFT) < 0 : (msg.wParam & MK_SHIFT) != 0;
    auto* event = gdk_event_new(GDK_SCROLL);
    auto& scroll = event->scroll;
    scroll.window = GDK_WINDOW(g_object_ref(gtk_widget_get_window(viewport)));
    scroll.time = msg.time;
    scroll.direction = GDK_SCROLL_SMOOTH;
    scroll.state = (ctrl ? GDK_CONTROL_MASK : 0) | (shift ? GDK_SHIFT_MASK : 0) |
                   (GetKeyState(VK_MENU) < 0 ? GDK_MOD1_MASK : 0);
    scroll.x = point.x;
    scroll.y = point.y;
    scroll.x_root = point.rootX;
    scroll.y_root = point.rootY;
    if (msg.message == WM_MOUSEHWHEEL || msg.message == WM_POINTERHWHEEL) {
        scroll.delta_x = delta;
    } else {
        scroll.delta_y = -delta;
    }
    auto* seat = gdk_display_get_default_seat(gtk_widget_get_display(viewport));
    gdk_event_set_device(event, gdk_seat_get_pointer(seat));
    // Enqueue once for the normal GtkScrolledWindow and ZoomControl handlers.
    // Returning REMOVE prevents GDK from also translating the original message.
    gdk_event_put(event);
    gdk_event_free(event);
    return GDK_FILTER_REMOVE;
}
}  // namespace
#endif

ScrollHandling::ScrollHandling(GtkAdjustment* adjHorizontal, GtkAdjustment* adjVertical):
        adjHorizontal(adjHorizontal), adjVertical(adjVertical) {}


ScrollHandling::ScrollHandling(GtkScrolledWindow* win):
        ScrollHandling(gtk_scrolled_window_get_hadjustment(win), gtk_scrolled_window_get_vadjustment(win)) {}


ScrollHandling::~ScrollHandling() = default;

auto ScrollHandling::getHorizontal() -> GtkAdjustment* { return adjHorizontal; }

auto ScrollHandling::getVertical() -> GtkAdjustment* { return adjVertical; }

void ScrollHandling::init(GtkWidget* xournal, Layout* layout) {
    this->xournal = xournal;
    this->layout = layout;
#if defined(GDK_WINDOWING_WIN32) && GTK_MAJOR_VERSION == 3
    if (auto* scroller = gtk_widget_get_ancestor(xournal, GTK_TYPE_SCROLLED_WINDOW)) {
        g_signal_connect_object(xournal, "event-after", G_CALLBACK(clearTabletIndicatorHover), scroller,
                                GConnectFlags(0));
    }
    auto* target = new NotebookWheelTarget{gtk_widget_get_parent(xournal)};
    gdk_window_add_filter(nullptr, routeNotebookWheel, target);
    g_signal_connect(target->viewport, "destroy", G_CALLBACK(+[](GtkWidget*, gpointer data) {
                         gdk_window_remove_filter(nullptr, routeNotebookWheel, data);
                         delete static_cast<NotebookWheelTarget*>(data);
                     }), target);
#endif
}


#define TEMP_FIX true

void ScrollHandling::setLayoutSize(int width, int height) {
    // after a page has been inserted the layout size must be updated immediately,
    // otherwise it comes down to a race deciding if scrolling happens normally or not
#if TEMP_FIX
    // Todo(Fabian): remove that fix, since it is conceptually wrong behavior
    //               the adjustment is/must be changed implicitly by the layout and the resulting expose event
    if (gtk_adjustment_get_upper(getHorizontal()) != width) {
        gtk_adjustment_set_upper(getHorizontal(), width);
    }
    if (gtk_adjustment_get_upper(getVertical()) != height) {
        gtk_adjustment_set_upper(getVertical(), height);
    }
#endif
}
