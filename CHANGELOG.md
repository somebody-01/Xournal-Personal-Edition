# Xournal++ 个人版 · 更新日志

[English](#english) · [发布流程](RELEASING.md) · [Release process](RELEASING.md#english)

## [v1.0.9](https://github.com/somebody-01/Xournal-Personal-Edition/releases/tag/v1.0.9) · 2026-12-25

- Windows 安装向导支持从个人版 v1.0.0 至 v1.0.8 直接原地升级。例如，v1.0.6 用户可以跳过 v1.0.7 和 v1.0.8。先备份笔记并退出个人版，再核对版本、目录和安装范围，点击 **确认升级**。笔记、设置、插件和现有快捷方式都会保留。
- 将带内嵌录音的笔迹、荧光笔标记或文字从一份笔记复制或剪切到另一份笔记时，录音和时间戳随选区一起粘贴。外链录音仍需单独备份。
- 调整选区或垂直间距时，自动保存会暂缓，避免恢复文件遗漏正在移动的内容。自动保存失败时，程序会保留上次可用的恢复文件并重试。
- 保存时核对内嵌录音的长度和 CRC-32 校验值，发现异常会停止保存，避免覆盖原笔记。兼容使用反斜杠的旧录音附件名，并在临时附件被占用时重试清理。
- 同一秒开始的多次录音会使用不同文件名。写入失败时会显示提示。修复部分采样率下长录音定位偏早、暂停后停止播放可能卡住的问题。
- 调整垂直间距或粘贴后重做时保留笔画顺序。复制当前页时保留选中的内容，编辑公式后也能继续正常保存。

## [v1.0.8](https://github.com/somebody-01/Xournal-Personal-Edition/releases/tag/v1.0.8) · 2026-12-25

- 修复没有 PDF 或整页图片背景的笔记重新保存后可能丢失内嵌录音的问题。保存、另存为和自动保存都会保留原有的内嵌录音。
- 钢笔笔迹、荧光笔标记和文字保留对应的录音时间戳。笔记中已有的内嵌 PDF 和批注也会保留。
- 外链录音仍需与笔记一起备份，保存时不会自动嵌入。升级前请备份含录音的笔记原件。已丢失的录音需要从原始音频或旧备份中找回。
- Windows 安装向导支持从 v1.0.7 原地升级，保留笔记、设置、插件和快捷方式。

## [v1.0.7](https://github.com/somebody-01/Xournal-Personal-Edition/releases/tag/v1.0.7) · 2026-12-25

- 直接打开 PDF、选择“标注 PDF”或把一个本地 PDF 拖入窗口后，保存或另存为 `.xopp` 会把 PDF 和批注放在同一个文件里。即使原 PDF 移动、改名或删除，重新打开笔记仍能看到完整页面。
- 整页图片背景也随笔记保存。自动保存的恢复文件同样包含 PDF 和图片背景。
- 旧笔记若依赖外部 PDF 或同名的 `.xopp.bg.pdf`，确认背景显示正常后重新保存即可内嵌。原件已丢失时，需先找回并重新指定 PDF。外链录音和旧版 `.xoj` 导出方式保持不变。
- Windows 安装向导支持从 v1.0.6 原地升级，保留笔记、设置、插件和快捷方式。

## [v1.0.6](https://github.com/somebody-01/Xournal-Personal-Edition/releases/tag/v1.0.6) · 2026-12-24

- 修复 Windows 上使用数位笔或笔尾橡皮时，横向和纵向滚动条随抬笔、落笔反复展开和收窄的问题。指针移到滚动条上时，滚动条仍会正常展开。
- 分屏时仍可将笔尖悬停在纸面上，直接用数位板拨盘滚动笔记。已有的滚动条位置和淡出设置保持不变。
- 安装向导支持从 v1.0.5 原地升级，保留笔记、设置、插件和快捷方式。

## [v1.0.5](https://github.com/somebody-01/Xournal-Personal-Edition/releases/tag/v1.0.5) · 2026-12-24

- 矩形选框与笔迹、文字框或图片部分相交即可选中整项，套索选择保持原样。
- 文字工具旁增加 **Aa** 入口，可在同一个窗口里设置字体、字号和文字颜色。保留已有工具栏布局。
- 简体中文关闭提示改为“是否保存对文档的更改？”，用“不保存”代替“丢弃”。
- 自动保存把附加的 PDF 放入恢复文件，避免在笔记旁另写背景副本。手动保存旧式笔记时保留原有的附件处理方式。
- 标题栏和“关于”窗口显示个人版名称及版本，作者和许可信息可展开查看。安装向导支持从 v1.0.4 原地升级。

## [v1.0.4](https://github.com/somebody-01/Xournal-Personal-Edition/releases/tag/v1.0.4) · 2026-12-22

- 个人版基于 Xournal++ v1.3.8 源码开发，内置 Goodnotes 可编辑 PDF 导入、快捷动作和自定义笔宽。首次启动时，工具栏自动显示在右侧，普通模式下隐藏侧边栏。布局、笔宽和快捷键都可以在软件里调整。
- 安装和升级都会自动把个人版加入 `.xopp`、`.xopt`、`.xoj` 和 `.pdf` 文件的“打开方式”列表。默认应用保持不变，可在 Windows 设置中自行调整。
- 安装包补齐了 Fontconfig 配置文件，解决了导出 PDF 时出现字体配置警告的问题。
- 保存笔记并退出个人版后，可在向导中确认从 v1.0.3 原地升级。原安装目录和安装范围保持不变。向导会保留笔记、个人设置、插件以及桌面和开始菜单中的快捷方式。
- 升级成功后，向导只清理旧版安装时写入、新版不再需要的文件。如果升级失败，向导会尝试恢复旧版。
- 每次打开主窗口仍会在后台检查新版，确认后才会在浏览器中打开下载链接，不会自动安装。

## [v1.0.3](https://github.com/somebody-01/Xournal-Personal-Edition/releases/tag/v1.0.3) · 2026-12-21

- 每次启动个人版主窗口，都会在后台检查一次 GitHub 正式版。当天再次打开也能收到新版提示。
- 确认后才会打开浏览器下载。命令行导出不弹提示，笔记和个人预设的处理方式保持不变。
- 修复 Windows 安装向导在目标文件夹尚未创建时可能提示“无法解析安装路径”的问题。

## [v1.0.2](https://github.com/somebody-01/Xournal-Personal-Edition/releases/tag/v1.0.2) · 2026-12-20

新的个人预设不再附带 ShapeLibrary。保留右侧工具栏、六个快捷动作和自定义笔宽。升级时沿用已有设置和插件。

## [v1.0.1](https://github.com/somebody-01/Xournal-Personal-Edition/releases/tag/v1.0.1) · 2026-12-20

- 程序启动时每天最多检查一次新版本。发现新版后会先询问，确认后才在浏览器中打开下载链接。
- 只在打开图形窗口后检查更新，命令行导出时不会弹出提示。

## [v1.0.0](https://github.com/somebody-01/Xournal-Personal-Edition/releases/tag/v1.0.0) · 2026-12-20 · 首个正式版

早先我陆续写了几个小工具自用。那会儿算是我的“蛮荒时期”，哪里不顺手就改哪里，既没用 Git 管理版本，也没记更新日志。

为了把这些小工具长期保存下来，也方便以后继续维护，我把 **v1.0.0** 定为 Xournal++ 个人版的第一个正式版。从这一版起，我用 Git 记录代码改动，并为每个版本写更新日志。

基于官方 Xournal++ 1.3.8，支持导入 Goodnotes 可编辑 PDF，提供右侧工具栏、六个快捷动作和自定义笔宽。

---

## English

**Xournal++ Personal Edition · Changelog**

### [v1.0.9](https://github.com/somebody-01/Xournal-Personal-Edition/releases/tag/v1.0.9) · 2026-12-25

- The Windows installer supports direct in-place upgrades from Personal Edition v1.0.0 through v1.0.8. For example, v1.0.6 users can skip v1.0.7 and v1.0.8. Back up your notebooks and close the app, then check the versions, folder and installation scope before confirming. Setup preserves notebooks, settings, plugins and existing shortcuts.
- When you copy or cut strokes, highlights or text between notebooks, pasting the selection also transfers its embedded recordings and timestamps. Back up externally linked recordings separately.
- Autosave waits while items are selected or you drag with the Vertical Space tool so the recovery file includes the items you move. If autosave fails, the app keeps the last usable recovery file and retries.
- On save, the app checks the length and CRC-32 checksum of each embedded recording. If a check fails, the original notebook stays intact. The app also recognizes older recording names with backslashes and retries cleanup when temporary attachments are in use.
- Recordings started in the same second get distinct filenames. Write failures now show a warning. Fixed early seeking in long recordings at some sample rates and a possible hang when stopping paused playback.
- Adjusting vertical space or redoing a paste preserves the drawing order. Duplicating a page includes selected items, and editing a formula no longer blocks subsequent saves.

### [v1.0.8](https://github.com/somebody-01/Xournal-Personal-Edition/releases/tag/v1.0.8) · 2026-12-25

- Fixed a bug that could cause embedded recordings to disappear when saving a notebook without a PDF or full-page image background. Save, Save As and autosave now keep those recordings embedded.
- Pen strokes, highlights and text retain their recording timestamps. Existing embedded PDFs and annotations stay in the notebook.
- Saving leaves external audio links intact. Back up linked audio files along with your notebooks, and keep a copy of the originals before upgrading. Recovering a lost recording requires the original audio or a backup that still contains it.
- The Windows installer supports in-place upgrades from v1.0.7 and keeps your notebooks, settings, plugins and shortcuts.

### [v1.0.7](https://github.com/somebody-01/Xournal-Personal-Edition/releases/tag/v1.0.7) · 2026-12-25

- Open a PDF, choose **Annotate PDF** or drag a single local PDF into the window. **Save** and **Save As** now embed the PDF alongside your annotations in the `.xopp` file. The pages remain visible if you move, rename or delete the original PDF.
- Notebooks also include full-page image backgrounds. Autosave embeds both PDF and image backgrounds in recovery files.
- For older notebooks that rely on an external PDF or a matching `.xopp.bg.pdf`, check that the pages display correctly and save again to embed the background. If the PDF is missing, locate a copy and relink it first. External audio links and legacy `.xoj` export work as before.
- The Windows installer supports in-place upgrades from v1.0.6 and keeps your notebooks, settings, plugins and shortcuts.

### [v1.0.6](https://github.com/somebody-01/Xournal-Personal-Edition/releases/tag/v1.0.6) · 2026-12-24

- Fixed a Windows issue that made both scrollbars expand and shrink each time you lifted or lowered a tablet pen or its eraser. Scrollbars still expand when you move the pointer over them.
- In split view, you can still hover the pen over the page and turn the tablet dial to scroll. Your scrollbar placement and fade settings stay the same.
- The installer supports in-place upgrades from v1.0.5 and keeps your notebooks, settings, plugins and shortcuts.

### [v1.0.5](https://github.com/somebody-01/Xournal-Personal-Edition/releases/tag/v1.0.5) · 2026-12-24

- Rectangle selection now picks up an entire stroke, text box or image on partial overlap. Lasso behavior is unchanged.
- The **Aa** button beside the text tool opens font, size and text color settings together. Existing toolbar layouts are preserved.
- The Simplified Chinese close dialog now asks whether to save changes and labels the discard action “不保存”.
- Autosave embeds attached PDFs in the recovery file to avoid creating extra background files beside notebooks. Manual saves retain the handling of legacy attachments.
- The title bar and About window identify Personal Edition and its version. Expand the credits to view authors and licensing information. The installer supports in-place upgrades from v1.0.4.

### [v1.0.4](https://github.com/somebody-01/Xournal-Personal-Edition/releases/tag/v1.0.4) · 2026-12-22

- Built from the Xournal++ v1.3.8 source code, Personal Edition includes a Goodnotes editable PDF importer, shortcut actions and custom tool widths. On first launch, the toolbar appears on the right and the sidebar is hidden in normal mode. You can adjust the layout, widths and shortcuts in the app.
- Installing or upgrading automatically adds Personal Edition to the Windows Open with list for `.xopp`, `.xopt`, `.xoj` and `.pdf` files. Your default apps stay the same. You can change them in Windows Settings.
- The installer now includes the missing Fontconfig configuration files, fixing a font configuration warning during PDF export.
- Save your notes and close Personal Edition, then confirm the in-place upgrade from v1.0.3 in the installer. Setup keeps your installation folder and scope, notebooks, settings, plugins and shortcuts on the desktop and Start menu.
- After a successful upgrade, setup removes only obsolete files installed by the previous version. If the upgrade fails, it tries to restore the previous version.
- The main window still checks for updates in the background at each launch and asks before opening the download link in your browser. Nothing is installed automatically.

### [v1.0.3](https://github.com/somebody-01/Xournal-Personal-Edition/releases/tag/v1.0.3) · 2026-12-21

- Each launch of the personal edition checks GitHub for a stable update in the background, even if you opened it earlier the same day.
- Confirm the prompt to download in your browser. Command-line exports stay quiet. Notebook and preset handling are unchanged.
- Fixed a Windows installer error when the selected destination folder did not yet exist.

### [v1.0.2](https://github.com/somebody-01/Xournal-Personal-Edition/releases/tag/v1.0.2) · 2026-12-20

New personal profiles no longer include ShapeLibrary. The right-hand toolbar, six shortcuts and custom widths remain available. Upgrades keep existing settings and plugins.

### [v1.0.1](https://github.com/somebody-01/Xournal-Personal-Edition/releases/tag/v1.0.1) · 2026-12-20

- The app checks for updates at startup at most once a day. When a newer version is available, it asks before opening the download link in your browser.
- Checks begin when the main window opens. Command-line exports run without update prompts.

### [v1.0.0](https://github.com/somebody-01/Xournal-Personal-Edition/releases/tag/v1.0.0) · 2026-12-20 · First official release

I think of those early days as my “Wild West” phase. I wrote a few small tools for myself and tweaked them as I went. I didn’t use Git or keep a changelog.

I wanted to keep these tools around and make them easier to maintain. I chose **v1.0.0** as the first official release of Xournal++ Personal Edition. From this version on, I track changes in Git and write release notes for each version.

Based on Xournal++ 1.3.8. The personal edition imports editable PDFs from Goodnotes and includes a right-hand toolbar, six shortcut actions and custom tool widths.
