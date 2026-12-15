# SRT 字幕解释器 · 语法与语义规则（2号）

> 对应代码：`parser.h` / `parser.cpp` / `parser_test.cpp`
> 输入：1号 `lex()` 输出的 `vector<Token>`（末尾附 `END`）
> 输出：`ParseResult{ vector<Subt>, vector<ParseWarning> }`

## 1. 层次划分

- **词法层（1号）**：只认 Token 的“形状”，产出 `SID / TIME / ARROW / BLANK / TEXT / TAG_OPEN / TAG_CLOSE / END`；不解析标签含义、不校验时间数值范围。
- **语法层（2号）**：按下面的文法检查字幕块结构（SID、时间行、正文区、块分隔），结构错误抛 `SyntaxError`（带行号）。
- **语义层（2号）**：在语法动作里完成 `TIME → Time` 解析、时间合法性校验、标签样式解释、多行正文拼接，产出 `Subt` 数组；语义问题记 `ParseWarning` 不中断解析。

## 2. 语法文法（EBNF，基于 Token 流）

```
File      → Blank* ( Block ( Blank+ Block )* )? Blank* END
Block     → SID TIME ARROW TIME Body
Body      → BodyItem*
BodyItem  → TEXT | TAG_OPEN | TAG_CLOSE

Blank     → BLANK
```

说明：

1. `Blank*` 允许文件开头、块间、文件末尾出现空行；`sample_tags.srt` 最后一块没有末尾空行，同样被文法接受。
2. `Body` 允许 0 个或多个 `TEXT / TAG_OPEN / TAG_CLOSE`；标签是否配对、含义是什么**不在文法层检查**，留给语义规则处理（真实 `subtitle.srt` 存在大量不配对的 `<i>` / `</ i>`，若把配对写进文法会导致真实文件无法解析）。
3. 标签跨行由词法层把 `TAG_OPEN/TAG_CLOSE` 的标签体空白去掉后交给语法层；正文里的空格、换行保留在 `TEXT.text` 中。

## 3. FIRST / FOLLOW 集

| 非终结符 | FIRST | FOLLOW |
|---|---|---|
| `File` | `{ BLANK, SID, END }` | `{ $ }` |
| `Block` | `{ SID }` | `{ BLANK, END }` |
| `Body` | `{ TEXT, TAG_OPEN, TAG_CLOSE, ε }` | `{ BLANK, END }` |
| `BodyItem` | `{ TEXT, TAG_OPEN, TAG_CLOSE }` | `{ TEXT, TAG_OPEN, TAG_CLOSE, BLANK, END }` |

## 4. 递归下降实现映射

| 文法成分 | 实现（`parser.cpp` 中 `parse()` 内） |
|---|---|
| `File` | 跳过开头 `BLANK`；循环读取 `SID` 开头的块；块后要求 `BLANK+` 或 `END`；结束时必须是 `END`，且 `END` 后无多余 Token |
| `Block` | `parse_sid` 解析 SID；`expect(TIME/ARROW/TIME)` 解析时间行；正文循环消费 `TEXT/TAG_OPEN/TAG_CLOSE`；`BlockBuilder::finish` 收尾 |
| `TimeLine` | `TIME` → `parse_time` 得 `begin`；校验 `ARROW.text == "-->"`；`TIME` → `parse_time` 得 `end`；随后做时间语义校验 |
| `Body` / `BodyItem` | 循环分派 `on_text / on_tag_open / on_tag_close`，遇到 `BLANK/END` 或其他结构 Token 停止；由外层检查块分隔 |

预测分析要点：`Block` 的 FIRST 只有 `SID`，遇到非 `SID` 的块开头直接报语法错误；`Body` 的 FOLLOW 是 `{BLANK, END}`，因此正文区不消费 `BLANK/END`。

## 5. 语义规则表

| 产生式 / Token | 语义动作 | 错误 / 警告 |
|---|---|---|
| `SID` | 纯数字转 `int sid` | 非纯数字或超 `int` 范围 → `SyntaxError` |
| `TIME` | `parse_time` 按固定位置取 `hh:mm:ss,mmm` 得 `Time` | 形状非法 → `SyntaxError`（词法已保证形状，正常不触发） |
| `TIME` 数值校验 | `Time::valid()`：分/秒 0–59、毫秒 0–999、时 ≥ 0 | 越界 → `ParseWarning`，保留记录 |
| `TIME` 先后关系 | `begin.to_ms() < end.to_ms()` | `begin >= end` → `ParseWarning`，保留记录 |
| `ARROW` | 检查文本为 `"-->"` | 否则 → `SyntaxError` |
| `TEXT` | 原样追加到 `content`、`raw`、当前样式待刷缓冲（**不 trim**） | — |
| `TAG_OPEN` 体为 `i`（大小写不敏感） | 置斜体 `italic = true` | 已有斜体时无操作 |
| `TAG_OPEN` 体含 `=` | 按逗号拆 `key=value`，解析 `font` / `color`；省略或非法时各自取默认（5号 / 黑色）；压栈保存外层样式，应用新样式 | 非法值 / 未知属性 → `ParseWarning` |
| `TAG_OPEN` 其他 | 忽略标签 | `ParseWarning` |
| `TAG_CLOSE` 体为 `/fc` | 弹出栈顶，恢复外层 `font/color` | 栈空（多余闭合）→ `ParseWarning`，忽略 |
| `TAG_CLOSE` 体为 `/i`（大小写不敏感） | 关闭斜体 `italic = false` | 未处于斜体 → `ParseWarning`，忽略 |
| `TAG_CLOSE` 其他 | 忽略标签 | `ParseWarning` |
| 块结束 | 刷新待定文本为 `StyleRun`；清空状态 | 仍有未闭合 font/color 栈帧或斜体 → `ParseWarning` 并自动闭合到块尾 |
| 块间 | 允许一个或多个 `BLANK`；最后一块后可直接 `END` | 块后紧跟 `SID` 等 → `SyntaxError`（缺空行分隔） |

## 6. 标签语义细则（选做部分）

- **默认样式**：字号 5 号、颜色 `black`、非斜体。
- **属性省略**：`< color=red>` → 5号红；`<font=2>` → 2号黑；`<font=3,color=red>` → 3号红。每个样式标签独立给出完整 font/color（省略项按默认值），不继承外层；`</fc>` 弹栈后恢复外层。
- **斜体与 font/color 独立共存**：`<i>` 只改斜体布尔值，不影响字号/颜色；可写 `<font=3,color=red><i>...</i></fc>`。
- **标签内空白无效**：词法层已去掉标签体内空格/换行，`<font=3,\ncolor=red>` 到语义层是 `font=3,color=red`。
- **正文空白有效**：`TEXT` 原样保留空格、换行、制表符，`content` 多行以 `\n` 连接。
- **容错策略（针对真实文件）**：
  - 孤立的 `</ i>` / `</ I>`：记 warning 并忽略；
  - 未闭合的 `<i>`：记 warning，斜体延续到块尾并自动闭合；
  - 真实 `subtitle.srt` 的 82 个孤立闭标签、7 个未闭合开标签因此不会中断解析。
- **字体值合法性**：`font` 必须是正整数（最多 9 位）；非法按 5 号处理并 warning。
- **颜色值合法性**：颜色名（字母/数字/`-`/`_`）或 `#rgb` / `#rrggbb`；非法按黑色处理并 warning。

## 7. 错误与警告分级

**抛 `SyntaxError`（结构错误，报错终止）**

- Token 流为空 / 缺少 `END` / `END` 后存在多余 Token
- 块开头不是 `SID`、SID 非纯数字或溢出
- 缺少 TIME / ARROW / TIME，或 ARROW 文本不是 `-->`
- 时间文本形状不合法
- 块结束后既不是 `BLANK` 也不是 `END`（含两块之间缺空行）

**记 `ParseWarning`（语义问题，保留记录继续解析）**

- 时间字段越界（分/秒 > 59、毫秒 > 999 等）
- `begin >= end`（时间倒挂）
- font/color 非法值、未知属性、未知开始/闭合标签
- 多余闭合标签、未闭合 font/color、未闭合斜体

## 8. 实测结果

| 测试对象 | 结果 |
|---|---|
| `subtitle.srt`（真实字幕） | 1309 块（SID 0..1308 连续），0 个语法错误，90 条 warning：时间倒挂 1（SID 21，L102）、孤立闭斜体 82、未闭合斜体 7；全部分段满足 `∑runs.text == content` |
| `sample_tags.srt`（选做样例） | 6 块，0 条 warning；第 2/3/4 块的标签分段与默认值、跨行标签、正文换行均符合题目要求 |
| 内置自测 `./parsertest` | 34 项全部通过 |
