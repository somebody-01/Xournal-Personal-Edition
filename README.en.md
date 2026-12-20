[简体中文](README.md) · **English**

# Xournal++ Personal Edition v1.0.2

**[Download the Windows x64 installer](https://github.com/somebody-01/Xournal-Personal-Edition/releases/download/v1.0.2/Xournal-Personal-Edition-v1.0.2-Setup-x64.exe)**

I built this personal edition on top of the official [Xournal++ 1.3.8 release](https://github.com/xournalpp/xournalpp/releases/tag/v1.3.8) to bring several of my favorite Goodnotes workflows to Windows. I can edit text, move images and erase handwriting after importing a handout, then switch between my favorite pens and colors with a single shortcut.

## Get started

Run the installer and choose an empty folder of its own. Leave **个人预设** (personal presets) selected to start with a Simplified Chinese interface, a right-hand toolbar, custom tool widths and the six shortcuts below. Open **Xournal++ Personal** from the Start menu.

You can keep the official edition installed. The two editions keep separate settings. New profiles in v1.0.2 no longer include ShapeLibrary. Upgrading keeps your existing settings and plugins.

## Keep editing your Goodnotes notes on Windows

1. In Goodnotes, export an **editable PDF** with the page background and annotations included.
2. Choose **File → Import Goodnotes Editable PDF…** in Personal. Select the PDF and save a new `.xopp` notebook.
3. Press `T` and click a converted text box to keep typing. Use rectangular selection to move images or strokes, or erase handwriting with the eraser.

The import summary counts the pen strokes, highlights, images and text boxes it converted. Scanned pages, text inside images and unsupported annotations stay on the page background.

## Changes I use every day

- **Fine-tune widths.** Choose the pen, highlighter or eraser. Right-click a width button on the toolbar or hold `Ctrl` and click it. Drag the slider or type a value from 0.05 to 20 mm, check the preview and save. Each tool remembers five widths independently.
- **Switch tools, colors and widths together.** Set up a tool, then choose **Edit → Manage Shortcut Actions…** and click **新建动作…** (New action). Assign a key combination or select a saved action and click **放到右侧工具栏** (Pin to the right toolbar). I use this to switch to a red pen when marking up a page.
- **Scroll with a tablet dial in split view.** Enable scrolling inactive windows on hover in Windows mouse settings. After scrolling in WPS, hover your pen over the page in Xournal++ and turn the dial. You can scroll your notes without clicking the page first.

## Personal preset shortcuts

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

Starting with v1.0.1, the app checks GitHub for stable releases in the background at startup, at most once per user per day. A prompt appears only for a newer version with a matching download. Confirming opens the download in your browser. Nothing is installed automatically. You can dismiss the prompt or work offline.

Choose **Help → 检查更新** (Check for updates) to open the [releases page](https://github.com/somebody-01/Xournal-Personal-Edition/releases) and download a version yourself.

To uninstall, save your notes, close the app and remove **Xournal++ Personal** under **Windows Settings → Apps → Installed apps**. Your notebooks and personal settings stay in place.

To upgrade, download the new installer, save your notes and close the app. If you used the installer for an earlier personal edition, uninstall **Xournal++ Personal** before running the new installer. You can keep the official edition.
