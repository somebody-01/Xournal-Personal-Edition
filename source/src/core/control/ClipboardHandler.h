/*
 * Xournal++
 *
 * The main Control
 *
 * @author Xournal++ Team
 * https://github.com/xournalpp/xournalpp
 *
 * @license GNU GPLv2 or later
 */

#pragma once

#include <limits>  // for numeric_limits
#include <memory>
#include <string>  // for string

#include <gdk-pixbuf/gdk-pixbuf.h>  // for GdkPixbuf
#include <gdk/gdk.h>                // for GdkAtom, GdkEvent
#include <glib.h>                   // for gchar, gulong
#include <gtk/gtk.h>                // for GtkClipboard, GtkSelectionData

class ObjectInputStream;
class EditSelection;
class ClipboardAudio;
class Document;
struct ClipboardSession;

class ClipboardListener {
public:
    virtual void clipboardCutCopyEnabled(bool enabled) = 0;
    virtual void clipboardPasteEnabled(bool enabled) = 0;
    virtual void clipboardPasteText(std::string text) = 0;
    virtual void clipboardPasteImage(GdkPixbuf* img) = 0;
    virtual Document* getDocument() const = 0;
    virtual void clipboardPasteXournal(ObjectInputStream& in, ClipboardAudio& recordings) = 0;
    virtual void deleteSelection() = 0;

    virtual ~ClipboardListener();
};

class ClipboardHandler {
public:
    ClipboardHandler(ClipboardListener* listener, GtkWidget* widget);
    virtual ~ClipboardHandler();

public:
    bool paste();
    void cancelPendingPastes();
    bool cut();
    bool copy();

    void setSelection(EditSelection* selection);

    void setCopyCutEnabled(bool enabled);

private:
    static void ownerChangedCallback(GtkClipboard* clip, GdkEvent* event, ClipboardHandler* handler);
    void requestTargets(bool paste);

private:
    std::shared_ptr<ClipboardSession> session;
    GtkClipboard* clipboard = nullptr;
    gulong handlerId = std::numeric_limits<gulong>::max();

    EditSelection* selection = nullptr;
};
