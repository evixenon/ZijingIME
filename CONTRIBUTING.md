# 贡献指南

字径的 Windows 和 Linux 版共用 `src/core` 中的输入规则和码表解析。用户操作见 [Windows 使用指南](WINDOWS.md)和 [Linux 试用指南](LINUX.md)。

## 提交改动

- 修改按键或候选行为时，请在 PR 中给出用测试文字写成的按键序列、预期上屏内容，以及实际验证的应用和输入框。
- 修改候选窗时，请验证首键出候选后能继续打码、选字和开始下一组输入，以及切换输入框后旧候选是否清除。
- 提交外部码表或其他素材时，请注明来源、版本和适用许可，并附上再分发条件及所需署名。

## Windows 构建与回归

使用 `bash windows/build.sh` 构建输入法和修改器，注册方法与发布包相同。可传入绝对路径作为构建目录，在原安装的 DLL 被占用时构建独立副本。

在 WSL 或 Linux 的仓库根目录运行 `bash tests/run.sh`，验证共用输入规则、码表草稿和保存后重载的候选顺序。可追加 `stage1`、`stage2` 或 `stage4` 单独验证。Windows 打包及手工验收见 [发布指南](RELEASES.md)。

## Linux 构建与回归

按 [Linux 试用指南](LINUX.md) 准备依赖。`make -C linux check` 在临时目录安装插件，用隔离的 Fcitx 5 实例和测试码表验证输入与重载，不需要正在运行的桌面会话。修改共享输入规则时同时运行 `bash tests/run.sh stage1`。

## Windows 本地诊断

在 `%LOCALAPPDATA%\ZijingIME` 创建空文件 `diagnostics.on`，再重载码表，即可开启诊断。`diagnostics.log` 只记录事件类型、结果和错误码。删除开关文件并重载即可关闭诊断。

## 单字检索数据

[独立字库的来源、清洗与验证](data/search/README.md)。检索数据与个人码表分开维护。
