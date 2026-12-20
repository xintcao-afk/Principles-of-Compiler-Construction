# SRT 字幕解释器 · 接口说明与现状（1号 → 全组）

> 更新: 2026-12-17 ｜ 1号词法、2号语法、3号平移/预览均已完成；4号运行验收已完成（100/100），详见第 11 节。
> **改动约定：改 `common.h` 必须通知全组，不要各改各的副本。**

## 0. 文件清单

| 文件 | 说明 |
|---|---|
| `common.h` | **全组公共契约**：Token 定义、LexError、词法器入口、Time/Subt 结构 |
| `lexer.cpp` | 1号词法分析器（含内置自测 + 文件模式） |
| `subtitle.srt` | 老师给的真实字幕（即课程平台下载的 view.php，已改名，原文件可删） |
| `sample_tags.srt` | 自造的选做测试数据（含 font/color 标签，因为真实文件里没有） |
| `lexer_output.txt` | 真实文件跑出来的 Token 流全量输出（可当报告素材） |
| `parser.h` / `parser.cpp` | **2号语法分析器 + 语义动作**（`parse_time`、标签样式、`vector<Subt>`） |
| `parser_test.cpp` | 2号内置自测（34 项）+ 文件模式 |
| `docs/grammar.md` | 2号：语法文法、FIRST/FOLLOW、语义规则表、错误/警告策略、实测结果 |
| `docs/data_structure.md` | 2号：`StyleRun` / `Subt` 扩展、接口与 3/4/5 号衔接说明 |
| `parser_output_sample.txt` | 2号自测与样例运行输出（报告素材） |

## 1. 编译运行

```bash
g++ -std=c++17 -Wall lexer.cpp -o lextest
./lextest                # 无参数: 跑内置自测（6 组用例）
./lextest subtitle.srt   # 文件模式: 输出 Token 流 + 统计
```

**与其他模块集成链接时**，给 lexer.cpp 加 `-DLEXER_NO_MAIN` 屏蔽其内置 `main`，避免重定义：

```bash
g++ -std=c++17 -Wall -DLEXER_NO_MAIN lexer.cpp parser.cpp parser_test.cpp -o parsertest
```

## 2. Token 契约（2号必读）

`lex(行数组)` 返回 `vector<Token>`，末尾附一个 `END`。各类型 `text` 字段的约定：

| type | text 内容 | 示例 |
|---|---|---|
| `SID` | 纯数字文本 | `"0"` |
| `TIME` | 12 字符 `hh:mm:ss,mmm` | `"00:00:01,000"` |
| `ARROW` | 固定 `"-->"` | `"-->"` |
| `BLANK` | 空 | 字幕块分隔符 |
| `TEXT` | 正文片段，**空格换行原样保留**（换行即 `\n` 含在 text 里） | `"English subtitle by : Eduun"` |
| `TAG_OPEN` | 去空白后的标签体 | `"font=3,color=red"`、`"i"` |
| `TAG_CLOSE` | 去空白后的标签体，**首字符为 `/`** | `"/fc"`、`"/i"` |
| `END` | 空 | 流结束 |

一块字幕的典型序列：`SID → TIME → ARROW → TIME → (TEXT | TAG_*)… → BLANK`。

**注意两点：**
1. `SID` 识别带前瞻：纯数字行只有当**下一行是时间行**时才算序号，否则归入正文——所以正文是 `2024` 不会被误判。
2. 词法层**不解析标签含义、不校验时间范围**（00-59 等归语义层）。TIME 只保证形状是 12 字符。

## 3. 模块边界（已定）

- **谁读文件**：`read_file_lines(path)` 已实现（去 `\r`、去 UTF-8 BOM、容忍末尾无换行）。定义现在在 `lexer.cpp` 里，**集成时移给 4号** 的 IO 模块。词法器只收 `vector<string>`。
- **错误策略**：普通 `<` 保留在正文中。以 `font=` 或 `color=` 开头的标签写到字幕块结尾仍缺少 `>` 时，抛 `LexError{line, msg}` 并终止。

## 4. time / Subt 结构（建议稿，2号/3号看）

`common.h` 里已给出 `Time` / `Subt`，其中**最重要的全组约定**：

> **时间一律转总毫秒（`long long`）做整数运算**（`Time::to_ms()` / `Time::from_ms()`）。
> 3号的平移 = `begin.to_ms() + delta`，进位借位问题自动消失，输出前转回时分秒。
> `Time::valid()` 已实现项目要求的范围校验（分 0-59、秒 0-59、毫秒 0-999）。

`TIME` 文本 → `Time` 的解析（`parse_time`）**归 2号**，在语义动作里做。

## 5. 标签处理现状（重要，全组要知道）

**真实 `subtitle.srt` 里没有题目示例的 `<font=..>/</fc>` 标签！** 实际内容：

- `<i>`（斜体开标签）× 16
- `</ i>`、`</ I>`（斜体闭标签，带空格/大写）× 91

词法层的处理：统一识别成 `TAG_OPEN/TAG_CLOSE`，只交**原始标签体**（如 `"/i"`、`"font=3,color=red"`），含义判断全部留给语义层。建议 2号这样解释：

- 体首 `/` → 闭合标签
- 体为 `"i"`（或 `"/i"`、`"/I"`）→ 斜体样式
- 体含 `=` → 按 `font=字号` / `color=颜色` 解析属性，**省略 font 用 5 号、省略 color 用黑色**（题目要求）
- 斜体和 font/color 怎么共存（比如 `<i>` 算不算一种样式）→ 组长定

选做的 font/color 演示数据用 `sample_tags.srt`（老师文件里没有，答辩前自己造）。

## 6. 真实字幕文件的特性（联调必读）

- CRLF（Windows）换行 → 已处理
- 共 **1309 块**字幕，SID 0..1308 **完全连续**（首行序号 `"0 "` 带尾随空格，词法器已兼容，见 lexer.cpp 用例3b）
- 标签只有 `<i>`/`</ i>`/`</ I>`，**无** font/color 标签
- 内容含冒号、数字、多行、全角标点（如"："）→ 词法全部正常

## 7. 各人分工与进度（基于现状）

| 人 | 基于现状要做的 |
|---|---|
| 2号 | **已完成**：`parser.h` / `parser.cpp` / `parser_test.cpp`，`parse(tokens)` 产出 `ParseResult{subs, warnings}`；`Subt` 新增 `runs`/`raw`，见 `docs/` 与第 9 节 |
| 3号 | **已完成**：时间平移、SRT 写回、HTML 预览，见第 10 节 |
| 4号 | **已完成**：串起整链并做独立验收，见第 11 节与 `docs/member4.md`；`read_file_lines` 暂未拆到 IO 模块（3号 `main.cpp` 可直接使用） |
| 5号 | 报告词法小节素材在 `lexer_output.txt` + 本文第 2/6 节；4号测试材料见第 11 节与 `output/`；大纲模板记得参考组里那份报告模板 doc |

## 8. 词法文法（1号报告小节素材）

```
<SID>    → 数字+                       （前瞻: 下一行须为 <TIME_LINE>）
<TIME>   → 两位数字 : 两位数字 : 两位数字 , 三位数字
<ARROW>  → "-->"                       （两侧允许空白）
<BLANK>  → 空行
<TEXT>   → 非标签的任意字符序列       （空格换行有效，普通 '<' 保留）
<TAG>    → '<' 标签体 '>'              （可在同一字幕块内跨行，标签体忽略空白）
```

三条核心设计（报告可直接引用）：
1. 结构行逐行分类，正文行**整段扫描不细切**——"内容含任意字符"难点由此消解；
2. 正文空格换行**保留**、标签体空格换行**丢弃**，两条规则在扫描器里分别实现；
3. 词法层只认形状，合法性校验与标签含义全部下放语义层（层次清晰，好答辩）。

## 9. 语法分析器（2号，已完成）

- 入口：`ParseResult parse(const std::vector<Token>& tokens)`（`parser.h`），不读文件、不做 IO、不修改 Token 流。
- 输出：`subs`（`vector<Subt>`，`content` 去标签纯文本、`runs` 样式分段、`raw` 规范化含标签原文）+ `warnings`（语义警告）。
- 错误策略：结构错误抛 `SyntaxError{line, msg}`；时间越界 / `begin>=end` / 标签不配对只记 `ParseWarning` 不中断。
- `common.h` 为 2号向后兼容扩展：新增 `StyleRun`，`Subt` 末尾新增 `runs`、`raw`（只增不改，需全组知情）。
- 编译运行：

```bash
g++ -std=c++17 -Wall -Wextra -DLEXER_NO_MAIN lexer.cpp parser.cpp parser_test.cpp -o parsertest
./parsertest                  # 34 项内置自测
./parsertest subtitle.srt     # 真实字幕: 1309 块, 90 条 warning
./parsertest sample_tags.srt  # 选做样例: 6 块 0 warning
```

- 实测：`subtitle.srt` 1309 块（SID 0..1308），90 条 warning（时间倒挂 1：SID 21 L102；孤立闭斜体 82；未闭合斜体 7）；`sample_tags.srt` 6 块 0 warning，标签/默认值/跨行标签/正文换行全部符合题目要求。
- 详细文法与语义规则见 `docs/grammar.md`，数据结构与 3/4/5 号衔接见 `docs/data_structure.md`。

## 10. 3号交付：时间平移 / SRT 写回 / HTML 预览（已完成）

- 模块接口与实现：`shift.h` / `shift.cpp`（`shift_subtitles`、`shift_subtitles_inplace`、`parse_shift_seconds`、`build_srt`、`build_html`）。
- 整链可执行入口：`main.cpp`（`read_file_lines → lex → parse → 平移 → 写回/预览`），可执行文件 `srttool`。
- 自测：`shift_test.cpp`（68 项，含真实文件 1309 块整链写回再解析验证）。
- 详细说明、算法、给 4/5 号的衔接与可复制命令：见 `docs/member3.md`；实跑产物在 `output/`。
- 编译（与 1、2 号联编必须 `-DLEXER_NO_MAIN`，MSVC 另加 `/utf-8`）：

```bash
g++ -std=c++17 -Wall -Wextra -DLEXER_NO_MAIN lexer.cpp parser.cpp shift.cpp main.cpp -o srttool
g++ -std=c++17 -Wall -Wextra -DLEXER_NO_MAIN lexer.cpp parser.cpp shift.cpp shift_test.cpp -o shifttest

./shifttest
./srttool sample_tags.srt --shift 2 -o sample_tags_plus2.srt --html sample_tags_plus2.html
./srttool subtitle.srt --shift 2 -o subtitle_plus2.srt --html subtitle_plus2_preview.html
```

- 未改动 `common.h` 及 1、2 号源码；`output/` 内含样例输出与运行日志，已由 4 号验收，5 号可直接取报告素材。

## 11. 4号交付：运行与测试（已完成）

- 整链入口：`main.cpp` → `build/srttool.exe`；编译命令与可复跑步骤见 `docs/member4.md`。
- 独立验收脚本：`tests/member4_acceptance.py`（Python 3.8+，仅标准库）；**100 项检查全部通过**。
- 基线自测：`lextest` 6 个用例正常，`parsertest` 34/0，`shifttest` 68/0。
- 主链验收：`sample_tags.srt` 6 条/0 警告、`subtitle.srt` 1309 条/90 警告；整体 `--shift 2` 后所有起止时间恰好 `+2000ms`，正文/SID/标签回读无丢失。
- 需求验收：2 秒平移、多行正文、默认样式、跨行标签、SID21 时间倒挂警告、UTF-8 中文和中文路径均已验证。
- 交付材料：`output/sample_tags_plus2.srt/.html`、`output/subtitle_plus2.srt`、`output/subtitle_plus2_preview.html`、`output/screenshots/` 4 张截图、`output/logs/`、`output/edge/`、`output/member4_test_summary.json`；详细说明见 `docs/member4.md`。
- 本次未改动 `common.h`、1/2/3 号源码和内置自测；`read_file_lines` 仍保留在 `lexer.cpp`，未拆独立 IO 模块，原因与可选拆分方案见 `docs/member4.md` 第 7.3 节。
