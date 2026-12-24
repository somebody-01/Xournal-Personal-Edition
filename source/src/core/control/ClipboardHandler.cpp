#include "ClipboardHandler.h"

#include <cstdint>
#include <set>      // for multiset, operator!=
#include <shared_mutex>
#include <string_view>
#include <utility>  // for move
#include <vector>   // for vector

#include <cairo-svg.h>      // for cairo_svg_surface_c...
#include <cairo.h>          // for cairo_create, cairo...
#include <gdk/gdkpixbuf.h>  // for gdk_pixbuf_get_from_surface
#include <glib-object.h>    // for g_object_unref, g_s...

#include "control/ClipboardAudio.h"
#include "control/tools/EditSelection.h"          // for EditSelection
#include "model/AudioElement.h"
#include "model/Element.h"                        // for Element, ELEMENT_TEXT
#include "model/Text.h"                           // for Text
#include "util/Util.h"                            // for DPI_NORMALIZATION_F...
#include "util/XojMsgBox.h"
#include "util/gtk4_helper.h"                     // for gtk_widget_get_clipboard
#include "util/safe_casts.h"                      // for as_unsigned
#include "util/serializing/BinObjectEncoding.h"   // for BinObjectEncoding
#include "util/serializing/ObjectInputStream.h"   // for ObjectInputStream
#include "util/serializing/ObjectOutputStream.h"  // for ObjectOutputStream
#include "view/ElementContainerView.h"            // for ElementContainerView
#include "view/View.h"                            // for Context

#include "config.h"  // for PROJECT_STRING

using std::string;

// GTK may complete a request either immediately or after a window closes.
// Invalidate the listener on destruction; callbacks own only this small guard.
struct ClipboardSession {
    ClipboardListener* listener = nullptr;
    std::uint64_t pasteGeneration = 0;
};

namespace {
struct ClipboardRequest {
    std::shared_ptr<ClipboardSession> session;
    bool paste;
    std::uint64_t generation;

    ClipboardListener* recipient() const {
        return paste && generation != session->pasteGeneration ? nullptr : session->listener;
    }
};
}  // namespace

ClipboardListener::~ClipboardListener() = default;

ClipboardHandler::ClipboardHandler(ClipboardListener* listener, GtkWidget* widget) {
    session = std::make_shared<ClipboardSession>();
    session->listener = listener;
    this->clipboard = gtk_widget_get_clipboard(widget);

    this->handlerId = g_signal_connect(this->clipboard, "owner-change", G_CALLBACK(&ownerChangedCallback), this);

    listener->clipboardCutCopyEnabled(false);
    requestTargets(false);
}

ClipboardHandler::~ClipboardHandler() {
    session->listener = nullptr;
    g_signal_handler_disconnect(this->clipboard, this->handlerId);
}

static GdkAtom atomXournal = gdk_atom_intern_static_string("application/xournal");
static GdkAtom atomWithAudio = gdk_atom_intern_static_string("application/x-xournalpp-selection-audio-v1");

auto ClipboardHandler::paste() -> bool {
    /* Request targets again, since the owner-change signal is not emitted on MacOS and under X11 with no XFIXES
     * extension. See https://docs.gtk.org/gdk3/struct.EventOwnerChange.html and
     * https://gitlab.gnome.org/GNOME/gtk/-/issues/1757 */
    requestTargets(true);
    return true;  // The request has been dispatched; the data may arrive later.
}

void ClipboardHandler::cancelPendingPastes() {
    // A Control can reuse its Document instance for a different notebook.
    // Invalidate both pending TARGETS and data requests, not future pastes.
    ++session->pasteGeneration;
}

auto ClipboardHandler::cut() -> bool {
    if (!this->copy()) {
        return false;
    }
    session->listener->deleteSelection();
    return true;
}

auto ElementCompareFunc(const Element* a, const Element* b) -> bool {
    if (a->getY() == b->getY()) {
        return (a->getX() - b->getX()) < 0;
    }
    return (a->getY() - b->getY()) < 0;
}

static GdkAtom atomSvg1 = gdk_atom_intern_static_string("image/svg");
static GdkAtom atomSvg2 = gdk_atom_intern_static_string("image/svg+xml");

// The contents of the clipboard
class ClipboardContents {
public:
    ClipboardContents(string text, GdkPixbuf* image, string svg, GString* str, gsize nativeSize):
            nativeSize(nativeSize) {
        this->text = std::move(text);
        this->image = image;
        this->svg = std::move(svg);
        this->str = str;
    }

    ~ClipboardContents() {
        g_clear_object(&this->image);
        g_string_free(this->str, true);
    }


    static void getFunction(GtkClipboard* clipboard, GtkSelectionData* selection, guint info,
                            ClipboardContents* contents) {
        GdkAtom target = gtk_selection_data_get_target(selection);

        if (target == gdk_atom_intern_static_string("UTF8_STRING")) {
            gtk_selection_data_set_text(selection, contents->text.c_str(), -1);
        } else if (target == gdk_atom_intern_static_string("image/png") ||
                   target == gdk_atom_intern_static_string("image/jpeg") ||
                   target == gdk_atom_intern_static_string("image/gif")) {
            gtk_selection_data_set_pixbuf(selection, contents->image);
        } else if (atomSvg1 == target || atomSvg2 == target) {
            gtk_selection_data_set(selection, target, 8, reinterpret_cast<guchar const*>(contents->svg.c_str()),
                                   static_cast<gint>(contents->svg.length()));
        } else if (atomXournal == target || atomWithAudio == target) {
            const auto size = target == atomWithAudio ? contents->str->len : contents->nativeSize;
            const bool skipHeader = target == atomXournal && contents->str->len != contents->nativeSize;
            const auto offset = skipHeader ? ClipboardAudio::headerSize : 0;
            gtk_selection_data_set(selection, target, 8, reinterpret_cast<guchar*>(contents->str->str + offset),
                                   static_cast<gint>(size));
        }
    }

    static void clearFunction(GtkClipboard* clipboard, ClipboardContents* contents) { delete contents; }

private:
    string text;
    GdkPixbuf* image;
    string svg;
    GString* str;
    gsize nativeSize;
};

static auto svgWriteFunction(GString* string, const unsigned char* data, unsigned int length) -> cairo_status_t {
    g_string_append_len(string, reinterpret_cast<const gchar*>(data), length);
    return CAIRO_STATUS_SUCCESS;
}

auto ClipboardHandler::copy() -> bool {
    if (!this->selection) {
        return false;
    }

    /////////////////////////////////////////////////////////////////
    // prepare xournal contents
    /////////////////////////////////////////////////////////////////

    ObjectOutputStream out(new BinObjectEncoding());

    out.writeString(PROJECT_STRING);

    this->selection->serialize(out);

    /////////////////////////////////////////////////////////////////
    // prepare text contents
    /////////////////////////////////////////////////////////////////

    std::multiset<const Text*, decltype(&ElementCompareFunc)> textElements(ElementCompareFunc);
    std::set<fs::path> recordings;

    for (const Element* e: this->selection->getElementsView()) {
        if (e->getType() == ELEMENT_TEXT) {
            textElements.insert(dynamic_cast<const Text*>(e));
        }
        if (const auto* audio = dynamic_cast<const AudioElement*>(e);
            audio && !audio->hasExternalAudioLink() && !audio->getAudioFilename().empty()) {
            recordings.insert(audio->getAudioFilename());
        }
    }

    GString* data = out.stealData();
    const auto nativeSize = data->len;
    if (!recordings.empty()) {
        try {
            auto* doc = session->listener->getDocument();
            std::shared_lock lock(*doc);
            const auto attachments = doc->getAudioAttachments();
            lock.unlock();
            ClipboardAudio::append(data, std::move(recordings), attachments);
        } catch (const std::exception& e) {
            g_string_free(data, true);
            XojMsgBox::showErrorToUser(nullptr, e.what());
            return false;
        }
    }

    string text{};
    for (const Text* t: textElements) {
        if (!text.empty()) {
            text += "\n";
        }
        text += t->getText();
    }

    /////////////////////////////////////////////////////////////////
    // prepare image contents: PNG
    /////////////////////////////////////////////////////////////////

    double dpiFactor = 1.0 / Util::DPI_NORMALIZATION_FACTOR * 300.0;

    int width = static_cast<int>(selection->getWidth() * dpiFactor);
    int height = static_cast<int>(selection->getHeight() * dpiFactor);
    cairo_surface_t* surfacePng = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, width, height);
    cairo_t* crPng = cairo_create(surfacePng);
    cairo_scale(crPng, dpiFactor, dpiFactor);

    cairo_translate(crPng, -selection->getOriginalXOnView(), -selection->getOriginalYOnView());

    xoj::view::ElementContainerView view(this->selection);
    view.draw(xoj::view::Context::createDefault(crPng));

    cairo_destroy(crPng);

    GdkPixbuf* image = gdk_pixbuf_get_from_surface(surfacePng, 0, 0, width, height);

    cairo_surface_destroy(surfacePng);

    /////////////////////////////////////////////////////////////////
    // prepare image contents: SVG
    /////////////////////////////////////////////////////////////////

    GString* svgString = g_string_sized_new(1048576);  // 1MB

    cairo_surface_t* surfaceSVG =
            cairo_svg_surface_create_for_stream(reinterpret_cast<cairo_write_func_t>(svgWriteFunction), svgString,
                                                selection->getWidth(), selection->getHeight());
    cairo_t* crSVG = cairo_create(surfaceSVG);

    cairo_translate(crSVG, -selection->getOriginalXOnView(), -selection->getOriginalYOnView());
    view.draw(xoj::view::Context::createDefault(crSVG));

    cairo_surface_destroy(surfaceSVG);
    cairo_destroy(crSVG);

    /////////////////////////////////////////////////////////////////
    // copy to clipboard
    /////////////////////////////////////////////////////////////////

    GtkTargetList* list = gtk_target_list_new(nullptr, 0);
    GtkTargetEntry* targets = nullptr;
    int n_targets = 0;

    // if we have text elements...
    if (!text.empty()) {
        gtk_target_list_add_text_targets(list, 0);
    }
    // we always copy an image to clipboard
    gtk_target_list_add_image_targets(list, 0, true);
    gtk_target_list_add(list, atomSvg1, 0, 0);
    gtk_target_list_add(list, atomSvg2, 0, 0);
    gtk_target_list_add(list, atomXournal, 0, 0);
    if (data->len != nativeSize) {
        gtk_target_list_add(list, atomWithAudio, 0, 0);
    }

    targets = gtk_target_table_new_from_list(list, &n_targets);

    auto* contents = new ClipboardContents(text, image, svgString->str, data, nativeSize);

    const bool copied = gtk_clipboard_set_with_data(
            this->clipboard, targets, static_cast<guint>(n_targets),
            reinterpret_cast<GtkClipboardGetFunc>(ClipboardContents::getFunction),
            reinterpret_cast<GtkClipboardClearFunc>(ClipboardContents::clearFunction), contents);
    if (copied) {
        gtk_clipboard_set_can_store(this->clipboard, nullptr, 0);
    } else {
        delete contents;
    }

    gtk_target_table_free(targets, n_targets);
    gtk_target_list_unref(list);

    g_string_free(svgString, true);

    return copied;
}

void ClipboardHandler::setSelection(EditSelection* selection) {
    this->selection = selection;

    session->listener->clipboardCutCopyEnabled(selection != nullptr);
}

void ClipboardHandler::setCopyCutEnabled(bool enabled) {
    if (enabled) {
        session->listener->clipboardCutCopyEnabled(true);
    } else if (!selection) {
        session->listener->clipboardCutCopyEnabled(false);
    }
}

void ClipboardHandler::ownerChangedCallback(GtkClipboard* clip, GdkEvent* event, ClipboardHandler* handler) {
    if (gdk_event_get_event_type(event) == GDK_OWNER_CHANGE) {
        handler->requestTargets(false);
    }
}

namespace {
void pasteClipboardImage(GtkClipboard*, GdkPixbuf* pixbuf, gpointer data) {
    std::unique_ptr<ClipboardRequest> request(static_cast<ClipboardRequest*>(data));
    if (auto* listener = request->recipient(); listener && pixbuf) {
        listener->clipboardPasteImage(pixbuf);
    }
}

void pasteClipboardContents(GtkClipboard*, GtkSelectionData* selectionData, gpointer data) {
    std::unique_ptr<ClipboardRequest> request(static_cast<ClipboardRequest*>(data));
    const auto length = gtk_selection_data_get_length(selectionData);
    const auto* bytes = reinterpret_cast<const char*>(gtk_selection_data_get_data(selectionData));
    if (!request->recipient() || length <= 0 || !bytes) {
        return;
    }
    try {
        ClipboardAudio recordings;
        std::string_view payload(bytes, as_unsigned(length));
        if (gtk_selection_data_get_target(selectionData) == atomWithAudio) {
            payload = recordings.parse(payload);
        }
        ObjectInputStream in;
        if (in.read(payload.data(), payload.size())) {
            if (auto* listener = request->recipient()) {
                listener->clipboardPasteXournal(in, recordings);
            }
        }
    } catch (const std::exception& e) {
        XojMsgBox::showErrorToUser(nullptr, e.what());
    }
}

void pasteClipboardText(GtkClipboard*, const gchar* text, gpointer data) {
    std::unique_ptr<ClipboardRequest> request(static_cast<ClipboardRequest*>(data));
    if (auto* listener = request->recipient(); listener && text) {
        listener->clipboardPasteText(text);
    }
}

static bool includesXournal(GtkSelectionData* selection_data, bool& withAudio) {
    GdkAtom* targets = nullptr;
    gint n_targets = 0;
    bool result = false;
    withAudio = false;

    if (gtk_selection_data_get_targets(selection_data, &targets, &n_targets)) {
        for (int i = 0; i < n_targets; i++) {
            result |= targets[i] == atomXournal;
            withAudio |= targets[i] == atomWithAudio;
        }
        g_free(targets);
    }

    return result || withAudio;
}

void receivedTargets(GtkClipboard* clipboard, GtkSelectionData* selectionData, gpointer data) {
    std::unique_ptr<ClipboardRequest> request(static_cast<ClipboardRequest*>(data));
    auto* listener = request->recipient();
    if (!listener) {
        return;
    }
    bool withAudio = false;
    const bool xournal = includesXournal(selectionData, withAudio);
    const bool text = gtk_selection_data_targets_include_text(selectionData);
    const bool image = gtk_selection_data_targets_include_image(selectionData, false);
    listener->clipboardPasteEnabled(xournal || text || image);
    if (!request->paste || !request->recipient()) {
        return;
    }
    // Never dispatch a paste using formats cached by a previous owner.
    if (xournal) {
        gtk_clipboard_request_contents(clipboard, withAudio ? atomWithAudio : atomXournal, pasteClipboardContents,
                                       request.release());
    } else if (text) {
        gtk_clipboard_request_text(clipboard, pasteClipboardText, request.release());
    } else if (image) {
        gtk_clipboard_request_image(clipboard, pasteClipboardImage, request.release());
    }
}
}  // namespace

void ClipboardHandler::requestTargets(bool paste) {
    gtk_clipboard_request_contents(clipboard, gdk_atom_intern_static_string("TARGETS"), receivedTargets,
                                   new ClipboardRequest{session, paste, session->pasteGeneration});
}
