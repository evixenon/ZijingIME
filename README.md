# 字径 · Zijing IME

字径是一款以小鹤音形为主的输入法。编码和候选留在不抢焦点的候选窗里，选字前应用正文保持原样。码表是可编辑、可用 Git 同步的 UTF-8 文本。

## 安装 Windows x64 版

1. 将仓库放在 Windows 本地磁盘。在 WSL 中安装提供 `x86_64-w64-mingw32-g++` 的 MinGW-w64 工具链，然后构建。

   ```bash
   bash windows/build.sh
   ```

2. 准备 `data/flypy.tsv`。格式和旧码表迁移方法见 [码表说明](data/README.md)。
3. 在 Windows 管理员命令提示符中进入仓库根目录，运行 `windows\register.cmd`。
4. 在 Windows 的中文（简体，中国）语言选项里添加 **字径 · Zijing IME**，然后按 `Win+Space` 切换。

卸载时先切换到其他输入法并在语言选项中移除字径，然后以管理员身份运行 `windows\unregister.cmd`。

[反馈](https://github.com/evixenon/ZijingIME/issues) · [贡献指南](CONTRIBUTING.md) · [第三方码表](THIRD_PARTY_NOTICES.md)
