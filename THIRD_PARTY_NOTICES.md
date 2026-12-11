# 第三方码表来源

## 本地试用包码表

`prototype/flypy.tsv` 取自本机 Rime 配置中的小鹤音形字典 `xhup.dict.yaml`，版本 `2016.11.15.0`。其 59,457 条词条与 `brglng/rime-xhup` 的同版字典逐行同序一致，差异为本项目的文件少了三条网址词条。上游同版说明记载该字典由小鹤官方码表生成。见[上游字典](https://github.com/brglng/rime-xhup/blob/524ef0c7ad31825664d45660bf91b0cf99791b48/xhup.dict.yaml)和[同版说明](https://github.com/brglng/rime-xhup/blob/524ef0c7ad31825664d45660bf91b0cf99791b48/README.md)。

本地试用包使用 `prototype/flypy.tsv`，包内路径为 `data/default.tsv`，首行标注字典名称和版本。这份字典的公开再分发许可尚待核实。

## 发布包默认码表

发布包使用仓库中的 `data/default.tsv`。当前码表的来源和公开再分发许可待确认。
