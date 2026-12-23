# 字径 · Zijing IME

字径是一款小鹤音形输入法，支持连续打码和四码唯一候选自动上屏。Windows 版还提供图形码表编辑器。码表使用 UTF-8 文本，可通过 Git 同步。

[下载 Windows x64 发布包](https://github.com/evixenon/ZijingIME/releases) · [Linux 试用版（Fcitx 5）](https://github.com/evixenon/ZijingIME/blob/main/LINUX.md)

## 安装 Windows x64 版

1. 从发布页下载 `ZijingIME-windows-x64.zip`，解压到准备长期使用的本地 NTFS 目录。码表修改器需要 Windows 10 1709 或更新版本。
2. 发布包自带默认码表。有个人码表时可替换解压目录中的 `data\default.tsv`。[码表格式与示例](data/README.md)
3. 在管理员命令提示符中运行 `windows\register.cmd`。
4. 在 Windows 的「中文（简体，中国）」语言选项中添加 **字径 · Zijing IME**，按 `Win+Space` 切换。

右键单击任务栏里的「中」或「英」，选择「码表编辑器」。保存后，字径在下一组打码开始时自动载入新版码表。

[使用、升级与卸载](WINDOWS.md) · [第三方码表来源](THIRD_PARTY_NOTICES.md) · [反馈](https://github.com/evixenon/ZijingIME/issues)
