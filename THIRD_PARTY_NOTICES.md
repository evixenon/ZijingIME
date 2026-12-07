# 第三方码表来源

## 本地试用包码表

`prototype/flypy.tsv` 取自本机 Rime 配置中的小鹤音形字典 `xhup.dict.yaml`，版本 `2016.11.15.0`。其 59,457 条词条与 `brglng/rime-xhup` 的同版字典逐行同序一致，差异为本项目的文件少了三条网址词条。上游同版说明记载该字典由小鹤官方码表生成。见[上游字典](https://github.com/brglng/rime-xhup/blob/524ef0c7ad31825664d45660bf91b0cf99791b48/xhup.dict.yaml)和[同版说明](https://github.com/brglng/rime-xhup/blob/524ef0c7ad31825664d45660bf91b0cf99791b48/README.md)。

本地试用包使用 `prototype/flypy.tsv`，包内路径为 `data/flypy.tsv`，首行标注字典名称和版本。这份字典的公开再分发许可尚待核实。

## 发布包默认码表

`data/default-flypy.tsv` 来自 OverflowCat 的[自由小鹤 1.2.0](https://github.com/OverflowCat/libre-flypy/releases/tag/1.2.0) 发布资产 `output.txt`。该版本的[上游说明](https://github.com/OverflowCat/libre-flypy/blob/0eddd3eafc1ad68b3b55f0565c10b7b92b104d51/README.md#协议)将生成的码表以 CC0 1.0 发布。字径保留首见顺序，去除完全重复的词条及含数字的编码，打包为 `data/flypy.tsv`。上游主要提供单字全码，部分编码与原版小鹤音形有差异。

上游使用 [yi-bai/ids](https://github.com/yi-bai/ids) 和 [mozillazg/pinyin-data](https://github.com/mozillazg/pinyin-data)。随包附有 CC0 及这两项来源的 MIT 许可文本。
