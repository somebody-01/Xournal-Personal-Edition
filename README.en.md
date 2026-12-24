[简体中文](README.md) · **English**

# Xournal++ Personal Edition

Personal Edition is a standalone Windows app based on [Xournal++](https://github.com/xournalpp/xournalpp). Import an editable PDF from Goodnotes to edit text, move images and erase handwriting. A single shortcut can switch pens and colors together.

**[Download the Windows x64 installer · v1.0.9](https://github.com/somebody-01/Xournal-Personal-Edition/releases/download/v1.0.9/Xournal-Personal-Edition-v1.0.9-Setup-x64.exe)** · [Full offline package and SHA-256 checksums](https://github.com/somebody-01/Xournal-Personal-Edition/releases/tag/v1.0.9) · [Changelog](CHANGELOG.md#english)

## Upgrade directly to v1.0.9

If you used the Windows installer for any Personal Edition release from **v1.0.0 through v1.0.8**, you can upgrade in place. For example, you can go **directly from v1.0.6 to v1.0.9** without uninstalling or installing v1.0.7 and v1.0.8 first.

1. Back up your notebooks and external attachments. If you have unsaved changes in an older version, use **Save As** to keep a separate copy and retain the original. Close all Personal Edition windows.
2. Run the v1.0.9 installer. On the **确认原地升级** (Confirm in-place upgrade) page, check the installed version, target version, installation folder and who the app is installed for.
3. Choose **确认升级** (Confirm upgrade). Setup preserves the folder, installation scope, notebooks, settings, plugins and existing desktop and Start menu shortcuts. Choose **取消** (Cancel) to keep the older version.

Setup checks the original installation records and program files. It stops if it cannot identify the installed version, finds modified program files or detects a downgrade. Leave the installation folder intact and review the message before retrying.

## Save and copy embedded recordings

Even in notebooks without a PDF or full-page image background, **Save** (`Ctrl+S`), **Save As** and autosave keep recordings already embedded in the `.xopp` file. Pen strokes, highlights and text retain their recording timestamps. Existing embedded PDFs and annotations stay in place, so you can keep working without importing the PDF again.

**Copy or cut between notebooks.** In v1.0.9, select strokes, highlights or text with embedded recordings and press `Ctrl+C` or `Ctrl+X`. Switch to the destination notebook, press `Ctrl+V` and save. The destination keeps its own copy of the recordings and their timestamps. If you use two windows, run v1.0.9 in both. Keep Personal Edition running and leave the clipboard contents intact until you paste.

One transfer can include up to 1,024 recordings, with a combined limit of 256 MiB including recording metadata. If the selection exceeds these limits or fails validation during copying, cutting leaves the original selection intact. On save, the app checks the length and CRC-32 checksum of embedded recordings. If a check fails, it stops the save to protect the original notebook.

**Check how your recordings are stored before backing up.** Older notebooks may link to separate audio files. Saving leaves those links intact and does not embed the files. Back up the audio files alongside your notebook. If a recording was lost after saving in an older version, look for the original audio or a backup that still contains it. Upgrading alone cannot restore a lost recording.

## Save a PDF and your annotations in one `.xopp` file

Press `Ctrl+O` to open a PDF, choose **File → Annotate PDF** or drag a single local PDF into the window. Add your notes, then press `Ctrl+S` or choose **Save As** to create an `.xopp` notebook. Once the save finishes, you can move, rename or delete the original PDF and still see the pages and annotations when you reopen the notebook. Full-page image backgrounds are embedded too. Autosave includes these backgrounds in recovery files.

If automatic loading of matching notebooks is enabled, opening or dropping a PDF may show the previously saved pages and annotations. Choose **File → Annotate PDF** to open the current PDF directly.

**To update an older notebook**, first back up the notebook and any PDF it uses, including a matching `.xopp.bg.pdf` attachment.

1. Open the notebook and check the pages. If the PDF is missing, locate the original or a backup and choose **Select another PDF** to relink it. Annotations alone cannot restore missing pages.
2. When the pages display correctly, save again or use **Save As** to create a new `.xopp`. Upgrading the app alone leaves older notebooks untouched.
3. Close the notebook, temporarily move the original PDF or attachment and reopen the newly saved `.xopp` to check the pages and annotations. Other notebooks may still need these files, so avoid deleting them in bulk.

Legacy `.xoj` export works as before.

## Selection, text and saving

- **Keep selected items in recovery files.** Autosave waits while items are selected or you drag with the Vertical Space tool. It retries at the next interval after you deselect the items or finish dragging. Pressing `Ctrl+S` finishes the current selection or spacing adjustment before saving. If autosave fails, the app keeps the last usable recovery file and retries at a later interval.
- **Drag an entire object after selecting part of it.** Draw a selection rectangle across a stroke or over part of a text box or image, then drag the selection. Lasso selection works as before.
- **Format text.** Click **Aa** beside the `T` tool or press `Ctrl+Shift+F` to choose the font, size and text color. The style applies to the whole text box. Custom layouts with a font button keep that button.
- **Close without saving.** In Simplified Chinese, choose **不保存** to leave the last saved version intact or **取消** to keep editing.

If both editions are installed, double-clicking a notebook may still open the official edition. Launch **Xournal++ Personal** and press `Ctrl+O` to open it. Starting with v1.0.5, the title bar identifies the edition and version.

## First installation

1. Run the downloaded `.exe`. Choose who can use the app, which shortcuts to create and an empty folder for Personal Edition. You can keep the official edition installed. Each edition stores its own settings.
2. Open **Xournal++ Personal** from a shortcut or run `bin\XournalPP-Personal.exe` in the installation folder.

Installing or upgrading automatically adds Personal Edition to the Windows **Open with** list for `.xopp` notebooks, `.xopt` templates, legacy `.xoj` notebooks and `.pdf` documents. Your default apps stay the same. To change a default, go to **Windows Settings → Apps → Default apps** and look up the file type.

On first launch, the app uses a Simplified Chinese interface with the toolbar on the right and the sidebar hidden in normal mode. The custom tool widths and six shortcut actions below are ready to use. You can change the layout, widths and shortcuts in the app at any time.

## Keep editing your Goodnotes notes on Windows

1. In Goodnotes, export an **editable PDF** with the page background and annotations included.
2. Choose **File → Import Goodnotes Editable PDF…** in Personal. Select the PDF and save a new `.xopp` notebook.
3. Press `T` and click a converted text box to keep typing. Use rectangular selection to move images or strokes, or erase handwriting with the eraser.

The import summary counts the pen strokes, highlights, images and text boxes it converted. Scanned pages, text inside images and unsupported annotations stay on the page background.

## Changes I use every day

- **Fine-tune widths.** Choose the pen, highlighter or eraser. Right-click a width button on the toolbar or hold `Ctrl` and click it. Drag the slider or type a value from 0.05 to 20 mm, check the preview and save. Each tool remembers five widths independently.
- **Switch tools, colors and widths together.** Set up a tool, then choose **Edit → Manage Shortcut Actions…** and click **新建动作…** (New action). Assign a key combination or select a saved action and click **放到右侧工具栏** (Pin to the right toolbar). I use this to switch to a red pen when marking up a page.
- **Keep scrollbars steady while writing.** The scrollbars no longer expand and shrink as you lift or lower the pen tip or eraser. Move the pointer over a scrollbar to expand and drag it.
- **Scroll with a tablet dial in split view.** Enable scrolling inactive windows on hover in Windows mouse settings. After scrolling in WPS, hover your pen over the page in Xournal++ and turn the dial. You can scroll your notes without clicking the page first.

## Default shortcuts

| Shortcut | Action |
|---|---|
| `Ctrl+Alt+Z` | Red pen, 0.76 mm |
| `Ctrl+Alt+X` | Partial eraser, 5 mm |
| `Ctrl+Alt+C` | Yellow highlighter, 3.66 mm |
| `Ctrl+Alt+A` | Rectangular selection |
| `Ctrl+Alt+S` | Undo |
| `Ctrl+Alt+D` | Redo |

The medium pen on the toolbar is 0.73 mm. The red pen shortcut stores its own 0.76 mm width. To change a binding, open **Edit → Manage Shortcut Actions…**.

## Updates and removal

Each time the main window opens, Personal Edition checks GitHub for a new stable release in the background. It asks before opening the download link in your browser. Nothing is installed automatically. You can also choose **Help → 检查更新** (Check for updates) to open the [releases page](https://github.com/somebody-01/Xournal-Personal-Edition/releases). Command-line exports run without update prompts.

To uninstall, save your notes and close Personal Edition. Remove **Xournal++ Personal** under **Windows Settings → Apps → Installed apps**. Your notebooks and personal settings stay in place.
