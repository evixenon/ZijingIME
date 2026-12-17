# 发布指南

Windows x64 发布包包含预编译的 DLL、码表修改器、安装和卸载脚本、安装与升级说明及 MinGW-w64 和 GCC 运行库许可。包内 `data/default.tsv` 是默认码表，`data/README.md` 提供测试词条例子。[安装](README.md#安装-windows-x64-版) · [升级与卸载](WINDOWS.md) · [第三方码表来源](THIRD_PARTY_NOTICES.md)

## 构建发布包

在 Ubuntu 或 Ubuntu WSL 的仓库根目录运行以下命令。

```bash
sudo apt-get install g++-mingw-w64-x86-64-posix
CXX=x86_64-w64-mingw32-g++-posix bash windows/build.sh
bash windows/package.sh windows/build/ZijingIME-windows-x64.zip
```

本地试用旧版小鹤音形字典时，运行 `bash windows/package.sh windows/build/ZijingIME-local-xhup.zip windows/build --local-xhup`。这份字典的公开再分发许可尚待核实。[码表来源](THIRD_PARTY_NOTICES.md)

向 GitHub 推送 `v*` 版本标签会触发 Release 工作流。工作流运行回归测试并构建 ZIP，然后创建同名 GitHub Release 并上传 ZIP。

发布前，在独立目录解压 ZIP，先用随包码表试装。另用独立测试码表验证候选编辑。在 Windows x64 上试装，单击任务栏的「中」或「英」验证中英文切换，右键打开码表编辑器，核对它显示的码表路径。在飞书和原生文本框验证连续打码、选字与上屏。用第一阶段的副本验证升级，保留含增词、删词和调序的码表，确认候选实际顺序。演练恢复旧版、卸载后从系统移除字径，以及重装后读取原码表。

按键回归：用独立测试码表给 `abcd` 配置「一、二、三、四」四个候选。在空文本框输入 `abcd`，按 `+`（`Shift+=`）到第二页，再按 `+` 应留在第二页，按 `-` 应回第一页；期间文本框应为空。再按 `=` 和 `1`，预期只上屏「四」。分别输入 `a`、`ab`、`abc`、`abcd` 并按逗号、`Shift+1` 或小键盘 `/`，预期编码与当前页保持不变，文本框不新增内容。清除编码后，逗号等符号应能正常输入。

回车回归：在 Windows 记事本的空白文档中输入 `abcd`，按 `+` 翻页后按回车，预期只上屏 `abcd`，候选窗关闭且不换行。再按一次回车，预期正常换行。输入测试码表中不存在的 `zzzz` 后按回车，预期只上屏 `zzzz`。
