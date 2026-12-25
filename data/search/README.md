# 独立检索字库

用于 Windows 和 Linux 本地试用，不读取、修改或合并 `default.tsv`。原始快照和生成表不纳入 Git 或公开发布包，公开分发前需分别核实数据授权。

## 从仓库根目录重建

将以下六个文件放入同一目录，保留文件名和原始字节。`prepare.py` 在写入前校验每份文件的 SHA-256，源文件变化时先复核差异，不要直接替换校验值。

- [libre-flypy 1.2.0 · output.txt](https://github.com/OverflowCat/libre-flypy/releases/download/1.2.0/output.txt)
- [汉语拆字字典 · chaizi-jt.txt](https://raw.githubusercontent.com/kfcd/chaizi/master/chaizi-jt.txt)
- [pinyin-data 0.16.2 · pinyin.txt](https://raw.githubusercontent.com/mozillazg/pinyin-data/0.16.2/pinyin.txt)

- [libre-flypy · roots.rs](https://raw.githubusercontent.com/OverflowCat/libre-flypy/0eddd3eafc1ad68b3b55f0565c10b7b92b104d51/src/roots.rs)
- [libre-flypy · my_ids.txt](https://raw.githubusercontent.com/OverflowCat/libre-flypy/0eddd3eafc1ad68b3b55f0565c10b7b92b104d51/my_ids.txt)
- [yi-bai/ids · ids_lv2.txt](https://raw.githubusercontent.com/yi-bai/ids/2f5edf58fe49e4a0dcaba73097756c5f0172da07/ids_lv2.txt)

```sh
python3 data/search/prepare.py .scratch/stage4-source
python3 tests/search_data.py
bash tests/run.sh stage4
bash windows/build.sh "$PWD/windows/build/search-trial"
bash windows/package.sh windows/build/search-trial/local.zip windows/build/search-trial --local-search
```

## 运行时字库

Linux 从个人码表所在目录读取 `search.tsv`，见仓库中的 `LINUX.md`。Windows 仅 `--local-search` 将 `build/search.tsv` 作为 `windows/build/ZijingSearch.tsv` 放入本地试用包。使用方法见 [Windows 使用指南](../../WINDOWS.md)。

每字一行，按 Unicode 码点递增：单字、原两位形码、双拼列表、完整形码列表。字段用 Tab 分隔，列表用空格分隔。最后一列可空，仍保留末尾 Tab。每字只返回一次，完整形码精确匹配优先，其次原两码精确匹配，最后前缀匹配，组内按码点排序。指定双拼时先精确过滤音节。

从 `output.txt` 取读音和原形码。按 `ids_lv2.txt` 的首选结构递归展开，有 `my_ids.txt` 结构时优先采用；按 `roots.rs` 区分通用和首末位置字根。只接收能完整展开且首尾与原形码一致的拆分，未通过的字仍可按原码检索。`manual.tsv` 每行填单字、Tab、2–32 位小写形码，可为同一字增补多个拆法，不替换自动结果。例如「傻」补 `rpw`，同时保留 `rw` 和 `rpkxbw`。代表笔画可用横 `a`、折 `v`、竖 `l`、撇 `p`、点或捺 `d`，不自动猜测。

## 清洗中间表（不随包）

`build/` 中均为无表头 UTF-8 TSV，按字段排序便于复核，行序不代表候选优先级。重复行合并，保留多音、多码、多拆法和重复部件。

| 文件 | 字段与规则 |
| --- | --- |
| `characters.tsv` | 单字、四位小写音形码。用于生成检索表。 |
| `readings.tsv` | 字、逗号分隔的带调拼音，保留原读音顺序，排除私用区。 |
| `components.tsv` | 部件、精确双拼音节。直接由部件读音去声调转换，多音分别列出，不依赖单字音形码。 |
| `structures.tsv` | 目标字、部件一、部件二、……。每种有序拆法一行，每个部件都有双拼码，目标字本身不必有音形码。 |
| `review.tsv` | 问题类型及原始字段。列出非法音形码、自引用、私用部件、缺读音部件及受影响的拆法。缺读音行末为该部件出现次数。 |

原始拆字表中的占位符 `□`、空拆法及不足两个部件的记录直接排除。清洗不推断缺字，不把偏旁自动替换成独体字。部件读音与拆字表仅供数据复核，不用于输入法检索。
