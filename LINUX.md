# 字径 · Linux 试用指南

字径是独立的 Fcitx 5 输入法，不需要 Rime。首版直接用文本编辑器维护码表。请先确认当前桌面会话已能使用 Fcitx 5。

## 构建和安装

需要 C++20 编译器、GNU Make、pkg-config 和 Fcitx 5 开发文件（`Fcitx5Core` 5.0.14 或更高版本）。在仓库根目录执行：

```sh
make -C linux
make -C linux check
sudo make -C linux install
```

安装只写入 Fcitx 5 的插件和配置目录，不安装或覆盖个人码表。打包时可用 `make -C linux install DESTDIR="$pkgdir"` 暂存文件。

## 连接个人码表

字径读取 `${XDG_DATA_HOME:-$HOME/.local/share}/zijing/default.tsv`。可以放一份自己的 [UTF-8 TSV 码表](data/README.md)，也可以从仓库根目录创建符号链接，直接使用 Git 管理的文件：

```sh
dir="${XDG_DATA_HOME:-$HOME/.local/share}/zijing"
mkdir -p "$dir"
ln -sT "$PWD/data/default.tsv" "$dir/default.tsv"
```

如果目标已存在，先确认是否为要保留的个人码表，不要直接覆盖。使用链接时请保留仓库目录，在编辑器中修改链接指向的源文件。手工编辑或 Git 更新后，下一组打码自动重载。读取失败时沿用上次加载的码表；从未成功加载时，按键交给应用。

## 启用和试用

重启 Fcitx 5，在输入法列表添加「字径」，保留原有键盘布局。用框架快捷键切换字径和英文键盘。切出或失焦会取消未上屏的编码。

- 按当前布局产生的小写字母打码。编码只显示在候选面板。四码唯一候选自动上屏；四码重码时继续输入字母，先提交原首选，再开始下一组。
- 每页三项，空格选当前页首项，`1`、`2`、`3` 选号。`-` 或 `PgUp` 上一页，`+`、`=` 或 `PgDn` 下一页。
- 有编码时，退格删一个字母，回车上屏原始字母，`Esc` 取消编码。没有编码时这些键交给应用。

### 单字检索（可选）

将[独立字库](data/search/README.md)生成的 `data/search/build/search.tsv` 放在 `default.tsv` 旁边，文件名为 `search.tsv`，也支持符号链接。首次检索时加载，缺少字库不影响日常输入。替换已加载的字库后需重启 Fcitx 5。

有未上屏的编码时按反引号 `` ` `` 进入单次检索。例如输入 `zu` 后按反引号，按形码查「跖」；输入 `vi` 后按反引号，再输入 `'zu`，按音形查「跖」。形码支持前缀，`vi'` 可只查读音。检索时不会自动上屏，回车不提交，按空格或数字选字后恢复日常输入。`Esc`、删空编码、切出或失焦取消检索。

### 桌面试用

在 niri 下分别试用 Alacritty、Chromium 和 Code - OSS，检查候选位置、连续输入、窗口切换与快捷键。用 Alacritty 运行 Neovim，在插入模式打一个字母，第一次 `Esc` 应取消编码，第二次应退出插入模式。

## 升级和卸载

升级时在更新后的源码目录重新构建、安装并重启 Fcitx 5。卸载时先在 Fcitx 5 中移除字径，执行 `sudo make -C linux uninstall`，再重启 Fcitx 5。个人码表与符号链接均保留。
