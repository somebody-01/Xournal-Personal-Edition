# Xournal++ 个人版 · 版本发布流程

[English](#english) · [更新日志](CHANGELOG.md) · [版本标签](https://github.com/somebody-01/Xournal-Personal-Edition/tags) · [发布记录](https://github.com/somebody-01/Xournal-Personal-Edition/releases)

### 保留跨版本升级路径

打包前，从上一正式版的发布页下载安装器和校验文件。在仓库根目录运行以下命令，将该安装器登记为下一版的升级来源。示例用于准备 v1.0.9，后续请换成当时的上一正式版。

```powershell
$version = 'v1.0.8'
$setup = "Xournal-Personal-Edition-$version-Setup-x64.exe"
$hash = (Get-Content SHA256SUMS.txt | Where-Object { $_.EndsWith("  $setup") }) -split '  ' | Select-Object -First 1
python -I -B source/windows-setup/register_upgrade.py --version $version --setup $setup --sha256 $hash
python -I -B source/test/upgrade_inventory.py -v
```

保留 `source/windows-setup/previous.json` 作为固定参照。登记工具从已核验的安装器提取差异，写入同目录的 `upgrade-history.json`。请提交历史清单并保留其中的旧条目。打包时会对照更新日志核查所有旧版，并为每一版内置独立的文件校验清单。在隔离环境中，除上一版直升外，也要验证跨过中间版本的升级，检查向导显示的实际来源版本、原安装范围及升级后数据。

### 发布步骤

1. **更新中英文日志。** 在仓库根目录的 [CHANGELOG.md](CHANGELOG.md) 中分别写好中文和英文条目。两处使用相同的版本号、发布日期和发布页链接，版本号沿用 `v主版本.次版本.修订号` 格式。
2. **核对安装程序并提交。** 检查程序版本、安装包名称和中英文 README 的下载链接。验证全新安装、从上一版确认升级、取消升级和升级失败后的恢复。首次启动时检查右侧工具栏、普通模式下隐藏的侧边栏、快捷动作和笔宽。确认安装和升级都会自动为 `.xopp`、`.xopt`、`.xoj` 和 `.pdf` 添加个人版“打开方式”，且不更改默认应用。升级应保留笔记、设置和插件，不影响官方版。把代码和日志一起提交到 `main`，记下发布提交的完整编号。
3. **预览标签附注。** 用本地发布工具从发布提交的 `CHANGELOG.md` 中按版本号提取中英文说明。核对预览，确保两种语言都齐全，且只包含本版改动。
4. **创建附注标签。** 用核对过的中英文日志作为标签附注和 GitHub 发布说明。让标签直接指向第 2 步的发布提交。标签时间取该提交的提交者时间，精确到秒并保留原始时区。
5. **同步到 GitHub 并核对发布内容。** 仅推送已获授权的 `main` 更新和本次标签，在 [GitHub Releases](https://github.com/somebody-01/Xournal-Personal-Edition/releases) 发布对应版本。确认标签对象类型为 `tag`，指向第 2 步的提交，核对时间和中英文说明。逐项检查 Windows x64 安装程序、完整离线包和 SHA-256 校验文件，确认下载链接有效、文件校验值一致。

## English

**Xournal++ Personal Edition · Release process**

[中文](RELEASING.md) · [Changelog](CHANGELOG.md#english) · [Tags](https://github.com/somebody-01/Xournal-Personal-Edition/tags) · [Releases](https://github.com/somebody-01/Xournal-Personal-Edition/releases)

### Preserve upgrades from older releases

Download the last published installer and its checksum file. Run the [PowerShell example above](#保留跨版本升级路径) from the repository root, substituting the last published version. Keep `source/windows-setup/previous.json` as the fixed reference. The registration tool verifies the installer and records the differences in `upgrade-history.json`. Commit this file with all earlier entries intact. The build checks coverage against the changelog and embeds a separate inventory for each source release. In an isolated environment, test both the previous version and an older release that skips intermediate versions. Verify the detected source version, original installation scope and user data after the upgrade.

### Release steps

1. **Update the bilingual changelog.** Add Chinese and English entries to the root [CHANGELOG.md](CHANGELOG.md#english). Use the same `vMAJOR.MINOR.PATCH` version, release date and release link in both sections.
2. **Check setup and commit the release.** Verify the app version, installer filename and download links in both READMEs. Test a fresh install, an upgrade from the previous version, cancellation and recovery after a failed upgrade. On first launch, check the right-hand toolbar, hidden sidebar in normal mode, shortcut actions and tool widths. Check that installation and upgrades automatically add Personal Edition to Open with for `.xopp`, `.xopt`, `.xoj` and `.pdf` without changing default apps. Verify that the upgrade preserves notebooks, settings and plugins and leaves the official edition unchanged. Commit the code and changelog together on `main` and record the full release commit ID.
3. **Preview the tag annotation.** Use the local release tool to extract the Chinese and English entries for this version from `CHANGELOG.md` at the release commit. Verify that both languages are present and only this version's changes appear.
4. **Create an annotated tag.** Use the verified text for both the tag annotation and the GitHub release notes. Point the tag directly at the commit from step 2. Use its committer timestamp as the tagger timestamp, preserving the original time zone and seconds.
5. **Push to GitHub and verify the release.** Push only the authorized update to `main` and the new tag, then publish the version on [GitHub Releases](https://github.com/somebody-01/Xournal-Personal-Edition/releases). Confirm the tag object has type `tag` and points to the commit from step 2. Check its timestamp and both languages. Verify the links for the Windows x64 installer, full package and SHA-256 checksums, then compare the downloaded files with the published checksums.
