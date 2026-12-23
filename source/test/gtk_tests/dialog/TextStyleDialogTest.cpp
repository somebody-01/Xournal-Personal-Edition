// SPDX-License-Identifier: GPL-2.0-or-later
#include <optional>

#include "gui/dialog/TextStyleDialog.h"

#include "GtkTest.h"

namespace {
// Look up the real controls in the dialog, independently of translations and row positions.
GtkWidget* findWidget(GtkWidget* root, GType type) {
    if (G_TYPE_CHECK_INSTANCE_TYPE(root, type)) {
        return root;
    }
    if (!GTK_IS_CONTAINER(root)) {
        return nullptr;
    }
    auto* children = gtk_container_get_children(GTK_CONTAINER(root));
    GtkWidget* match = nullptr;
    for (auto* item = children; item && !match; item = item->next) {
        match = findWidget(GTK_WIDGET(item->data), type);
    }
    g_list_free(children);
    return match;
}

class TextStyleDialogTest: public GtkTest {
    void runTest(GtkApplication*) override {
        const Color chosen(32, 83, 214);
        auto rgba = Util::rgb_to_GdkRGBA(chosen);
        for (int response: {GTK_RESPONSE_APPLY, GTK_RESPONSE_CANCEL}) {
            SCOPED_TRACE(response);
            std::optional<XojFont> appliedFont;
            std::optional<Color> appliedColor;
            int completions = 0;
            TextStyleDialog panel(XojFont("Sans", 12), Colors::black,
                                  [&](const XojFont* font, std::optional<Color> color) {
                                      ++completions;
                                      if (font) {
                                          appliedFont = *font;
                                      }
                                      appliedColor = color;
                                  });
            auto* dialog = GTK_DIALOG(panel.getWindow());
            gtk_widget_realize(GTK_WIDGET(dialog));
            auto* content = gtk_dialog_get_content_area(dialog);
            auto* font = findWidget(content, GTK_TYPE_FONT_BUTTON);
            auto* color = findWidget(content, GTK_TYPE_COLOR_BUTTON);
            ASSERT_NE(font, nullptr);
            ASSERT_NE(color, nullptr);
            ASSERT_TRUE(gtk_widget_get_visible(font));
            ASSERT_TRUE(gtk_widget_get_visible(color));
            ASSERT_NE(gtk_dialog_get_widget_for_response(dialog, response), nullptr);

            // Programmatic setters don't emit the user confirmation signals.
            gtk_font_chooser_set_font(GTK_FONT_CHOOSER(font), "Serif 21");
            g_signal_emit_by_name(font, "font-set");
            gtk_color_chooser_set_rgba(GTK_COLOR_CHOOSER(color), &rgba);
            g_signal_emit_by_name(color, "color-set");
            EXPECT_EQ(completions, 0);
            gtk_dialog_response(dialog, response);
            ASSERT_EQ(completions, 1);
            if (response == GTK_RESPONSE_APPLY) {
                ASSERT_TRUE(appliedFont);
                EXPECT_EQ(appliedFont->getName(), "Serif");
                EXPECT_EQ(appliedFont->getSize(), 21);
                EXPECT_EQ(appliedColor, chosen);
            } else {
                EXPECT_FALSE(appliedFont);
                EXPECT_FALSE(appliedColor);
            }
        }
    }
};
TEST_F(TextStyleDialogTest, FontSizeAndColorAreAppliedTogetherOrCancelled) {}

class TextColorOnlyTest: public GtkTest {
    void runTest(GtkApplication*) override {
        std::optional<Color> applied;
        TextStyleDialog panel(XojFont("Unavailable Family", 17), Colors::black,
                              [&](const XojFont* font, std::optional<Color> color) {
                                  EXPECT_EQ(font, nullptr);
                                  applied = color;
                              });
        auto* dialog = GTK_DIALOG(panel.getWindow());
        gtk_widget_realize(GTK_WIDGET(dialog));
        auto* button = findWidget(gtk_dialog_get_content_area(dialog), GTK_TYPE_COLOR_BUTTON);
        ASSERT_NE(button, nullptr);
        auto rgba = Util::rgb_to_GdkRGBA(Colors::red);
        gtk_color_chooser_set_rgba(GTK_COLOR_CHOOSER(button), &rgba);
        g_signal_emit_by_name(button, "color-set");
        gtk_dialog_response(dialog, GTK_RESPONSE_APPLY);
        EXPECT_EQ(applied, Colors::red);
    }
};
TEST_F(TextColorOnlyTest, DoesNotReplaceAnUnavailableFont) {}
}  // namespace
