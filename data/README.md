# 码表

Linux 版使用用户数据目录中的 `zijing/default.tsv`。Windows 安装目录中的 `data/default.tsv` 可编辑，也可用个人码表替换。[随包码表来源](../THIRD_PARTY_NOTICES.md)

码表使用 UTF-8，每行依次写字词、一个 Tab 和一到四个小写英文字母。重码候选按文件顺序排列。空行、`#` 开头的注释和无效行自动跳过。

已有原型码表时，可将 `prototype/flypy.tsv` 复制为安装目录中的 `data/default.tsv`。已有旧版安装时，可用升级脚本迁移 `data/flypy.tsv`。[升级步骤](../WINDOWS.md#升级与恢复)

保存或 Git 同步码表后，字径在下一组打码开始时自动载入新版码表。Windows 版也可按 `Ctrl+左 Alt+F12` 手动重载。文件读取失败时，该实例继续使用上次加载的码表。如果尚未加载过码表，普通按键交给应用。

可在自己的 Git 仓库中同步个人 `data/default.tsv`。提交前确认同步范围符合码表来源的许可。

## 测试码表

在独立测试安装中备份现有码表，再用文本编辑器将以下两行写入 UTF-8 的 `data/default.tsv`。字词和编码之间按一次 Tab。

```tsv
甲	abcd
甲方	jk
```

输入 `abcd` 应在第四键上屏「甲」。用修改器在 `abcd` 新增「乙」，保存后，输入 `abcd` 应显示两条候选，按 `2` 上屏「乙」。将「乙」调到首位并保存，输入 `abcda` 应先上屏「乙」，再以 `a` 开始下一组编码。
