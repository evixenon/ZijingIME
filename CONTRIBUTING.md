# 贡献指南

字径目前以 Windows 输入兼容性和小鹤音形日常输入为重点。构建、注册和卸载方法见 [README](README.md)。

## 提交改动

- 修改按键或候选行为时，请在 PR 中给出用测试文字写成的按键序列、预期上屏内容，以及实际验证的应用和输入框。
- 修改候选窗时，请验证首键出候选后能继续打码、选字和开始下一组输入，以及切换输入框后旧候选是否清除。
- 提交外部码表或其他素材时，请注明来源、版本和适用许可，并附上再分发条件及所需署名。

## 共用输入规则回归

在 WSL 或 Linux 的仓库根目录运行下列命令。测试用独立临时码表检查顶屏、空码、切换、提交失败和码表校验。

```bash
test_dir=$(mktemp -d)
g++ -std=c++17 -Wall -Wextra -Wpedantic -Isrc/core \
    tests/stage1.cpp src/core/code_table.cpp src/core/input_state.cpp -o "$test_dir/stage1"
"$test_dir/stage1" "$test_dir/table.tsv"
```

## 本地诊断

在 `%LOCALAPPDATA%\ZijingIME` 创建空文件 `diagnostics.on`，再重载码表，即可开启诊断。`diagnostics.log` 只记录事件类型、结果和错误码。删除开关文件并重载即可关闭诊断。
