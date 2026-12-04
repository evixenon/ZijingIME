# FlyCode

以小鹤音形为主的输入法，优先支持 Windows 和 Arch 系 Linux。当前可试用的是 Windows x64 原型。

产品行为与平台交付要求见 [需求文档](docs/requirements.md)。

## Windows 原型安装和试打

1. 在 Windows 切回原来的输入法。在管理员命令提示符运行以下命令，注册当前版本的 DLL。之前装过原型的应用如果仍加载旧版，完全退出该应用再打开。

   ```cmd
   C:\Users\Administrator\repos\ime\prototype\register.cmd
   ```

2. 如果 **FlyCode Prototype** 未出现在输入法列表，在 Windows「设置 → 时间和语言 → 语言和区域 → 中文（简体，中国）→ 语言选项 → 添加键盘」里添加它。用 `Win+Space` 切换。
3. 在飞书点一下输入框，连续输入 `s`、`a`。`s` 的候选是「三」「随」，输入 `a` 后更新为 `sa` 和「撒」。选字前正文应保持不变。按空格上屏，再连续输入 `nihc`，按下最后一个字母时应自动追加「你好」。

空格选本页首选，数字 `1`–`3` 选本页对应候选，`Page Up` / `Page Down` 翻页。退格删掉末尾编码，`Esc` 或切换输入框取消未确认的编码。当第四个字母补全编码且该编码只有一个候选时，立即上屏。

## 编辑码表

直接编辑 `C:\Users\Administrator\repos\ime\prototype\flypy.tsv`。用 UTF-8 保存，每行是「字词、一个 Tab、1 到 4 个小写英文字母」。空行和 `#` 开头的注释会被略过。增词时加一行，改码时改第二列，删词时删掉对应行。同码词条按文件里的先后顺序显示。

例如，找到 `三<Tab>s` 和 `随<Tab>s`，把「随」这一行移到「三」前面。保存后，在目标应用里切到 **FlyCode Prototype**，按 `F5` 重新加载。然后打 `s` 再按空格，应上屏「随」。切换回这个输入法时也会读取码表。如果改坏了文件，候选窗会显示「码表读取失败」，当前应用会保留上一次成功加载的词条。

当前工作区的初始 `flypy.tsv` 来自本机 Rime 用户目录中的 `xhup.dict.yaml`，版本 `2016.11.15.0`。这个文本文件可随源码通过 Git 同步。在新工作区准备相同格式的码表时，可以提取该 Rime 文件中 `...` 之后的词条，按原顺序另存为 `prototype/flypy.tsv`。

## 卸载与重编译

先切回原输入法。在 Windows 语言设置中移除 **FlyCode Prototype**，然后在管理员命令提示符运行 `C:\Users\Administrator\repos\ime\prototype\unregister.cmd`。注册期间保留 DLL 和码表的路径。

在 WSL 安装 x64 MinGW-w64 C++ 编译器后，从项目根目录运行 `bash prototype/build.sh`。文件生成在 `prototype/build/FlyCodeEditableAuto.dll`。如果应用仍占用 DLL，退出用过该版本的应用后再重编译。
# ZijingIME
