# 数据结构与接口说明（2号 >> 3号 / 4号 / 5号）

> 对应文件：`common.h`（契约，2号做了向后兼容扩展）、`parser.h`、`parser.cpp`、`parser_test.cpp`
> 规则：改 `common.h` 必须通知全组；本次仅**新增**字段，1号已有词法代码和 3/4 号现有用法不受影响。

## 1. 公共结构（`common.h`）

### 1.1 `Time`（1号已定义，保持不变）

| 字段/方法 | 含义 |
|---|---|
| `int hour, minute, second, msecond` | 时、分、秒、毫秒 |
| `long long to_ms() const` | 转总毫秒；3号平移/比较用 |
| `static Time from_ms(long long)` | 总毫秒转回 `Time` |
| `bool valid() const` | 分 0–59、秒 0–59、毫秒 0–999、时 ≥ 0 |

### 1.2 `StyleRun`（2号新增）

| 字段 | 类型 | 默认值 | 含义 |
|---|---|---|---|
| `text` | `std::string` | — | 本段文本，可含 `\n`；空格/换行与原文一致 |
| `font_size` | `int` | `5` | 字号；省略或非法时已由 2号解析为 5 |
| `color` | `std::string` | `"black"` | 颜色；省略时解析为 `"black"` |
| `italic` | `bool` | `false` | 是否斜体（`<i>`），与 font/color 独立 |

### 1.3 `Subt`（2号扩展）

| 字段 | 类型 | 含义 |
|---|---|---|
| `sid` | `int` | 字幕序号 |
| `begin` / `end` | `Time` | 起止时间 |
| `content` | `std::string` | **去标签纯文本**；多行以 `\n` 连接；空格/换行原样保留（不 trim） |
| `runs` | `std::vector<StyleRun>` | **选做：样式分段**；与 `content` 等价，含普通文本段，默认值已解析 |
| `raw` | `std::string` | **规范化后的原始内容**（保留标签，标签内空白已去）；无标签时 `raw == content`；供 SRT 写回选择 |

不变式（自测逐块验证）：

1. `runs` 各段 `text` 顺序拼接 **等于** `content`；
2. `runs` 中不存在空段，相邻同样式段已合并；
3. 无标签字幕：`runs.size() == 1`（默认 5号/黑/非斜体），`raw == content`。

示例（`sample_tags.srt` 第 4 块）：
- `content`: `"sub\ntitle tag spans lines,\ncontent newlines stay"`
- `runs`: `("sub\ntitle", 3, red, false)` + `(" tag spans lines,\ncontent newlines stay", 5, black, false)`
- `raw`: `"<font=3,color=red>sub\ntitle</fc> tag spans lines,\ncontent newlines stay"`

## 2. 2号接口（`parser.h`）

```cpp
struct SyntaxError { int line; std::string msg; };   // 结构错误，抛出，报错终止
struct ParseWarning { int line; std::string msg; };  // 语义警告，不中断
struct ParseResult {
    std::vector<Subt>         subs;
    std::vector<ParseWarning> warnings;
};

bool parse_time(const std::string& text, Time& out); // 12 字符形状解析，不查范围
ParseResult parse(const std::vector<Token>& tokens); // 语法分析 + 语义动作
```

- `parse()` **不读文件、不做 IO、不修改 Token 流**；输入是 `lex()` 的输出，必须含 `END`。
- 结构错误抛 `SyntaxError{line, msg}`；语义问题只记入 `ParseResult::warnings` 并照常产出 `Subt`。
- 调用方（4号）负责捕获 `LexError` 与 `SyntaxError` 并打印行号；`warnings` 可按需打印或忽略。

## 3. 编译与运行

```bash
# 内置自测 + 文件模式(与1号词法器联编, 用 -DLEXER_NO_MAIN 屏蔽 lextest 的 main)
g++ -std=c++17 -Wall -Wextra -DLEXER_NO_MAIN lexer.cpp parser.cpp parser_test.cpp -o parsertest

./parsertest                  # 34 项内置自测
./parsertest subtitle.srt     # 真实字幕: 1309 块, 90 条 warning
./parsertest sample_tags.srt  # 选做样例: 6 块 0 warning, 打印每块 runs
```

`parser.cpp` 与 `lexer.cpp` 一起编译时必须加 `-DLEXER_NO_MAIN`；4号最终总入口也一样。

## 4. 与其他模块的衔接

### 4号（集成）

```cpp
auto lines  = read_file_lines(path); // 1号现实现, 后续移入 4号 IO 模块
auto tokens = lex(lines);
auto result = parse(tokens);
// result.subs 交给 3号平移/写回; result.warnings 决定是否打印
```

- 语法分析器不碰文件、不打印；错误类型 `LexError`（1号）和 `SyntaxError`（2号）都带 `line` 与 `msg`。
- 块间空行、开头/末尾空行已容忍；`sample_tags.srt` 末块无空行可正常解析。

### 3号（平移 / SRT 写回 / HTML 预览）

- **平移**：只改 `begin.to_ms() + delta` / `end.to_ms() + delta` 再 `Time::from_ms`，`content/runs/raw` 不动。
- **HTML 预览**：直接遍历 `Subt::runs` 渲染；`font_size` → CSS `font-size`（如 `${font_size}px` 或按组里约定映射），`color` 直接作 CSS 颜色，`italic` → `<i>` 或 `font-style: italic`。默认值已解析好，无需再判空。
- **SRT 写回**可三选一（由组里定）：
  1. 写 `raw`：保留并规范化原标签（`</ i>` → `</i>`，标签内换行已去），适合真实文件尽量无损；
  2. 写 `content`：输出纯文本，去掉所有标签；
  3. 由 `runs` 重建 `<font=..,color=..>...</fc>` / `<i>` 标签。
  推荐：**真实文件用 `raw`（或 `content`），带样式样例用 `raw`/`runs`**；不要直接拿 `content` 期望保留标签。

### 5号（报告）

- 文法、FIRST/FOLLOW、语义规则表、错误/警告策略、实测统计见 `docs/grammar.md`，可直接作为报告“语法规则 / 语义规则 / 运行结果”素材。
- 数据结构说明见本文档第 1–2 节。
- 实测输出可用 `./parsertest`、`./parsertest sample_tags.srt`、`./parsertest subtitle.srt` 复现（样例输出见 `parser_output_sample.txt`）。

## 5. 本次 `common.h` 变更与需组长确认项

**变更**（向后兼容，只增不改）：新增 `StyleRun`；`Subt` 末尾新增 `runs`、`raw` 两字段。旧代码用 4 个字段初始化 `Subt` 仍可编译。

**已按建议实现、需组长确认的策略**：

1. **斜体纳入样式**：`<i>` / `</i>` 作为独立 `italic` 布尔，与 font/color 共存；真实文件不配对的斜体标签按“孤立闭合忽略 + 未闭合自动闭合到块尾”容错，记 warning 不中断。
2. **语义问题不中断**：时间字段越界、`begin >= end`（真实 SID 21）、标签异常均记 warning 并保留记录；只有结构错误才抛 `SyntaxError`。否则真实 `subtitle.srt` 无法通过。
3. **`content` 去标签、`raw` 留标签**：`content` 保持题目原始 `Subt` 语义（正文文本）；如需 SRT 写回保留标签，用 `raw` 或 `runs`。
4. **`raw` 是规范化文本**：标签体空白已去、标签文本大小写保留（如 `</ I>` 保留大写 I，但 `</ i>` 会变成 `</i>`）；不是逐字节原文。
