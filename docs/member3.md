# 3号交付说明：时间平移 · SRT 写回 · HTML 样式预览

> 对应分工：**3号 —— 时间平移与样式预览**
> 负责：实现时间平移、SRT 导出和 HTML 样式预览；与 1、2 号接好程序入口，交给 4 号完整项目、可复制的运行命令和测试样例。
> 更新：2026-12-15 ｜ 3号已完成并自测通过（68 项自测全过）

## 0. 文件清单（3号新增，未改动 1、2 号任何文件）

| 文件 | 说明 |
|---|---|
| `shift.h` | 3号模块接口：`ShiftError`、`SRT_MAX_MS`、平移 / 解析秒数 / SRT 导出 / HTML 预览 |
| `shift.cpp` | 3号实现：毫秒域平移、SRT 格式化、独立 HTML 预览生成 |
| `main.cpp` | **整链可执行入口**：`read_file_lines → lex → parse → shift → build_srt / build_html`，可直接给 4 号作集成参考或直接采用 |
| `shift_test.cpp` | 3号自测（68 项检查，含真实文件 1309 块整链回读验证） |
| `docs/member3.md` | 本文档：接口、设计、算法、命令、测试结果、给 4/5 号的衔接说明 |
| `output/` | 实跑产物：平移后 SRT、HTML 预览、纯文本 SRT、自测输出、命令行运行日志 |

**没有改动**：`common.h`、`lexer.cpp`、`parser.h`、`parser.cpp`、`parser_test.cpp`、`sample_tags.srt`、`subtitle.srt`。

## 1. 接口（`shift.h`）

```cpp
struct ShiftError { int sid; std::string msg; }; // sid=-1 表示与具体字幕无关的错误

constexpr long long SRT_MAX_MS = (9999LL * 3600 + 59 * 60 + 59) * 1000 + 999;

bool parse_shift_seconds(const std::string& text, long long& out_ms);
// "2" -> 2000, "-1.5" -> -1500, "+0.25" -> 250；四舍五入到毫秒；非法返回 false

std::vector<Subt> shift_subtitles(const std::vector<Subt>& subs, long long delta_ms);
void shift_subtitles_inplace(std::vector<Subt>& subs, long long delta_ms);
// delta_ms > 0 延后，< 0 提前；只改 begin/end，sid/content/runs/raw 不动
// 失败抛 ShiftError；原地版强异常安全（先全校验再写回，抛异常时原数组不变）

std::string format_srt_time(const Time& t);                 // "hh:mm:ss,mmm"
std::string build_srt(const std::vector<Subt>& subs, bool strip_tags = false);
std::string build_html(const std::vector<Subt>& subs, const std::string& title,
                       long long delta_ms = 0, const std::string& source_name = "");
```

与 1、2 号的衔接点（全部沿用既有契约，没有新约定）：

- `read_file_lines(path)`（1号，定义在 `lexer.cpp`）→ `vector<string> lines`
- `lex(lines)`（1号）→ `vector<Token>`（末尾含 `END`）
- `parse(tokens)`（2号，`parser.h`）→ `ParseResult{subs, warnings}`
- 本模块直接消费 `Subt`：`sid`、`begin`、`end`、`content`、`runs`（`StyleRun`）、`raw`

## 2. 编译（两种环境任选）

### 2.1 g++（MinGW / Linux / macOS，与 1、2 号文档一致）

```bash
# 整链工具
g++ -std=c++17 -Wall -Wextra -DLEXER_NO_MAIN lexer.cpp parser.cpp shift.cpp main.cpp -o srttool
# 3号自测
g++ -std=c++17 -Wall -Wextra -DLEXER_NO_MAIN lexer.cpp parser.cpp shift.cpp shift_test.cpp -o shifttest
```

### 2.2 MSVC（Windows，VS 2022 x64 Native Tools Command Prompt）

```bat
mkdir build
cl /nologo /std:c++17 /EHsc /utf-8 /W3 /DLEXER_NO_MAIN lexer.cpp parser.cpp shift.cpp main.cpp /Fe:build\srttool.exe /Fo:build\
cl /nologo /std:c++17 /EHsc /utf-8 /W3 /DLEXER_NO_MAIN lexer.cpp parser.cpp shift.cpp shift_test.cpp /Fe:build\shifttest.exe /Fo:build\
```

注意两点：
- 与 1、2 号联编**必须加 `-DLEXER_NO_MAIN`**（屏蔽 `lexer.cpp` 自带 `main`，否则重定义）。
- MSVC 必须加 `/utf-8`，否则源码里的中文提示/HTML 文案按系统代码页解析会乱码。

## 3. 可复制的运行命令与预期结果

在仓库根目录（含 `subtitle.srt` / `sample_tags.srt` 的目录）执行：

```bash
# ① 选做样例：整体延后 2 秒，同时导出 SRT 和 HTML 预览
./srttool sample_tags.srt --shift 2 -o sample_tags_plus2.srt --html sample_tags_plus2.html

# ② 真实字幕：整体延后 2 秒，同时导出 SRT 和 HTML 预览
./srttool subtitle.srt --shift 2 -o subtitle_plus2.srt --html subtitle_plus2_preview.html

# ③ 提前 0.5 秒（选做样例首块 00:00:01,000 -> 00:00:00,500）
./srttool sample_tags.srt --shift -0.5 -o sample_tags_minus0_5.srt

# ④ 只导出纯文本（去掉 <font=..>/<i> 等全部标签）
./srttool sample_tags.srt --strip-tags -o sample_tags_plain.srt

# ⑤ 精确毫秒平移
./srttool sample_tags.srt --shift-ms 250 -o sample_tags_plus250ms.srt

# ⑥ 预期失败：提前过多（首块 00:00:01 提前 3 秒 -> 负时间），不产生输出文件
./srttool sample_tags.srt --shift -3 -o should_not_exist.srt
# 输出: 平移失败: SID 0: 平移后时间早于 00:00:00,000（提前量过大），退出码 1

# ⑦ 3号自测
./shifttest
# 预期: 自测结束: 通过 68 项, 失败 0 项
```

命令行选项：`-s/--shift <秒>`、`--shift-ms <毫秒>`、`-o/--out <文件>`、`--strip-tags`、`--html <文件>`、`--title <标题>`、`-q/--quiet`、`-h/--help`。完整帮助见 `./srttool --help`。

### 实测结果（本次真跑，对应 `output/` 下文件）

| 命令 | 关键输出 | 产物 |
|---|---|---|
| `sample_tags.srt --shift 2 -o ... --html ...` | 6 条字幕 / 0 警告；`+2.000 s (+2000 ms)`；时间范围 `00:00:03,000 -> 00:00:52,000` | `output/sample_tags_plus2.srt`、`output/sample_tags_plus2.html` |
| `subtitle.srt --shift 2 -o ... --html ... -q` | 1309 条字幕 / 90 条语义警告；时间范围 `00:00:03,000 -> 01:54:06,900` | `output/subtitle_plus2.srt`、`output/subtitle_plus2_preview.html` |
| `sample_tags.srt --strip-tags -o ...` | 6 条纯文本，无 `<` 标签 | `output/sample_tags_plain.srt` |
| `sample_tags.srt --shift -0.5 -o ...` | 首块 `00:00:00,500 --> 00:00:24,500` | `output/sample_tags_minus0_5.srt` |
| `sample_tags.srt --shift -3 -o ...` | 报错退出 1，未生成文件 | —（验证无半成品） |
| `./shifttest` | 通过 68 / 失败 0 | `output/shift_test_out.txt` |

完整命令与终端输出见 `output/cli_run_log.txt`。
中文标题/中文路径实测：`--title "选做样例 · 整体延后 2 秒"` 生成的 HTML 中 `<title>` 与 `<h1>` 严格 UTF-8 解码正确；中文输入文件名、中文输出 SRT/HTML 路径均正常写出。

## 4. 设计说明（可直接作 5 号报告素材）

### 4.1 时间平移（毫秒域整数运算）

**核心约定**（沿用 `common.h`）：所有时间先转总毫秒 `Time::to_ms()`，平移只做一次整数加法，再用 `Time::from_ms()` 还原时分秒毫秒：

```
new_begin = Time::from_ms(begin.to_ms() + delta_ms)
new_end   = Time::from_ms(end.to_ms()   + delta_ms)
```

- 进位 / 借位（59 秒 → 60 秒进分、59 分进时、999 毫秒进秒）由毫秒加法自然完成，不需要逐字段处理；
- 例：`00:00:59,500 + 2 s = 00:01:01,500`；`00:59:59,999 + 2 ms = 01:00:00,001`；`09:59:59,999 + 2 s = 10:00:01,999`（十位进位）；`23:59:59,999 + 1 ms = 24:00:00,000`；
- 返回值只写回 `begin` / `end`，`sid`、`content`、`runs`、`raw` 逐字节保持不变（保留多行、空格、标签）；
- **错误策略**：任一结果 `< 0`（提前过量）、超过 `9999:59:59,999`、原时间字段不合法（如分钟 60）时抛 `ShiftError`（带 `sid`），整批不写回；
  - 原地版 `shift_subtitles_inplace` 采用"两遍法"：第一遍全校验并算好新时间，第二遍统一写回 → **强异常安全**（抛异常时原数组完全不变）；
- **复杂度**：时间 O(n)、额外空间 O(n)；纯函数版 `shift_subtitles` 不修改入参。

**秒字符串解析规则**（`parse_shift_seconds`，手写精确解析，不依赖浮点误差）：可选 `+/-`、必须带整数部分、可选小数部分；小数第 4 位四舍五入到毫秒（`0.0005 s -> 1 ms`、`1.9999 s -> 2000 ms`）；拒绝 `""`、`"1."`、`".5"`、`"1e3"`、带空格等写法；步长限制在 ±`9999:59:59,999`。

### 4.2 SRT 写回（`build_srt`）

格式：

```
<sid>\n
<begin hh:mm:ss,mmm> --> <end hh:mm:ss,mmm>\n
<body>\n
\n                      ← 块间一个空行（下一块开头补 '\n'）
...
<body>\n                ← 文件末尾恰好一个 '\n'
```

- **正文取 `Subt::raw`**（2号规范化后的含标签文本）：保留 `<font=3,color=red>…</fc>`、`<i>…</i>` 等标签，真实字幕尽量无损；仅标签体内空白被去掉（如 `< color=red>` → `<color=red>`、`</ i>` → `</i>`）、SID 行尾随空格去掉（`0 ` → `0`）；正文里的空格、换行原样保留。
- `strip_tags = true` 时取 `Subt::content`（去标签纯文本），用于只要文字的场合。
- 不采用"由 `runs` 重建标签"：真实字幕里斜体标签存在孤立闭合/未闭合（2号按其容错策略解析），重建会改变原始写回结果；`raw` 更能保持原样。
- 输出 UTF-8 无 BOM、LF 换行；SID 使用原 `Subt::sid`，不重排。
- **回读自测**：写出的 SRT 再经 `lex → parse`，真实文件仍为 1309 块 / 90 警告，且每块的 `begin/end` 恰好 `+2000 ms`、`sid/content/raw/runs` 完全一致；`sample_tags.srt` 写回再解析同样 6 块 0 警告、数据全一致。

### 4.3 HTML 样式预览（`build_html`）

- **渲染来源**：直接遍历 2 号解析好的 `Subt::runs`（`StyleRun{text, font_size, color, italic}`），不再重新解析标签；默认值 5 号 / 黑色 / 非斜体已由 2 号填好。
- **样式映射**：

| 字段 | 渲染方式 |
|---|---|
| `font_size` 1–7 | CSS `font-size`：12 / 14 / 18 / 22 / **28（默认 5 号）** / 36 / 48 px；≤0 按 12px，>7 封顶 64px |
| `color` | CSS `color`；仅接受颜色名（字母/数字/`-`/`_`）或 `#rgb` / `#rrggbb`，非法回退 `black` |
| `italic` | CSS `font-style: italic` |

- **空格与换行有效**：`.caption { white-space: pre-wrap; }`，`runs` 文本里的空格、`\n` 真实保留并换行显示；跨行标签解析出的同一段文本（如 `sub\ntitle`）按原换行显示。
- **安全**：所有文本（标题、正文、来源名）经 `escape_html` 转义 `& < > " '`，颜色白名单校验，杜绝内容里的 `<script>`、`<img onerror=…>` 或属性注入；自测专门用恶意样例验证。
- **编码**：程序内部字符串统一 UTF-8；Windows 下 `argv` 默认是 GBK，直接拼进 UTF-8 HTML 会把标题写乱码，因此 `main.cpp` 用 `GetCommandLineW` 取宽字符命令行、按 Windows 引号规则拆分后转 UTF-8；输出文件用 `std::filesystem::u8path` 打开。中文 `--title`、中文输入/输出路径均已实测正常。
- 每条字幕一张卡片：序号、起止时间、时长；`end <= begin` 时显示"结束时间不晚于开始时间"红色提示（如真实文件 SID 21）；正文为空显示"（空字幕）"。
- 纯静态单文件（内联 CSS、无 JS、无外部资源，可离线双击打开、可直接截图/打印）；页眉显示条数、时间范围、平移量、来源文件名；预览底色为浅色，确保默认黑色文字可见。
- 兼容手工构造的 `Subt`：若 `runs` 为空而有 `content`，回退按默认 5 号黑渲染。

## 5. 自测覆盖（`shift_test.cpp`，68 项）

- **T01 秒数解析**：正/负/小数、四舍五入边界、非法串、超上限；
- **T02 毫秒域进位**：秒→分、分→时、时十位进位、24 小时、格式补零、往返一致；
- **T03 平移语义**：+2s / -1s / +1h2m5s；边界恰好 0 合法；原数组不被修改；`sid/content/runs/raw` 不变；
- **T04 错误与强异常安全**：提前过量（SID 0）、超上限、步长超范围、原字段越界（分钟 60）、抛异常后原数组不变；
- **T05 SRT 写回**：首行/空行/末尾换行、标签保留、纯文本去标签、写回再解析逐字段一致、空数组；
- **T06 真实文件整链**：1309 块 / 90 警告 → +2s → 写出 → 再解析 1309 块 / 90 警告；全部时间差恰好 2000ms；全部 `sid/content/raw/runs` 一致；保留 `<i>` / `</i>`；
- **T07 HTML 预览**：文档结构、标题转义、平移/来源信息、6 张/1309 张卡片、时间显示、字号/颜色/斜体映射（3 号红、2 号黑、省略字号默认 5 号、默认黑）、跨行标签与正文换行保留、恶意内容转义与非法颜色回退、空字幕占位、空数组页面。

## 6. 给 4 号（集成 / 运行与测试）

1. `main.cpp` 已经是可运行的整链入口，**可直接采用**；若按分工把 `read_file_lines` 迁到你的 IO 模块，只需替换 `main.cpp` 里的这一处调用，接口不变。
2. 集成调用顺序与异常处理：

```cpp
try {
    auto lines  = read_file_lines(input_path);      // 1号（集成后归 4号 IO）
    auto tokens = lex(lines);                        // 1号
    ParseResult result = parse(tokens);              // 2号
    shift_subtitles_inplace(result.subs, delta_ms);  // 3号（delta_ms==0 可跳过）
    if (!out_srt.empty())  write(build_srt(result.subs, strip_tags));
    if (!out_html.empty()) write(build_html(result.subs, title, delta_ms, source_name));
} catch (const LexError& e) {      // 第 e.line 行词法错误
} catch (const SyntaxError& e) {   // 第 e.line 行语法错误
} catch (const ShiftError& e) {    // SID e.sid（-1 表示全局）平移错误
} catch (const std::exception& e) { // 如文件打不开（read_file_lines 抛 runtime_error）
}
```

3. 退出码约定：`0` 成功；`1` 数据/IO 错误（词法、语法、平移、写文件）；`2` 命令行参数错误。语义警告（`result.warnings`）不中断，按条打印 `[警告] 第 N 行: …`，`-q` 只隐藏明细。
4. 编译务必带 `-DLEXER_NO_MAIN`（MSVC 另加 `/utf-8`）；`parser_test.cpp`、`shift_test.cpp`、`main.cpp` 各有独立 `main`，**一次只能选一个**与 `lexer.cpp parser.cpp shift.cpp` 链接。
   - 另：`main.cpp` 里 `#include "common.h"` 必须放在 `<windows.h>` 之前（Windows 的 `TEXT` 宏会破坏 `TokenType::TEXT`）。
5. 4 号验收可直接复用：`sample_tags.srt`（选做标签/默认值/跨行）、`subtitle.srt`（真实 1309 块/90 警告）、`--shift 2`、`--shift -0.5`、`--shift -3`（预期报错）、`--strip-tags`、`--html`。

## 7. 给 5 号（报告素材）

- **本模块在整体流程中的位置**：`源文件 → 词法分析（1号）→ 语法分析 + 语义动作（2号）→ 时间平移（3号）→ SRT 写回 / HTML 样式预览（3号）`。
- **可引用数据**：真实字幕 1309 块、90 条语义警告，整体延后 2 秒后时间范围 `00:00:03,000 → 01:54:06,900`；选做样例 6 块 0 警告；写回再解析逐块零差异；自测 68 项全过。
- **可放报告的表 / 图**：第 4.3 节字号映射表；`output/sample_tags_plus2.html` 截图（展示 3 号红、省略字号默认 5 号、跨行标签保留换行、默认黑色）；`output/subtitle_plus2_preview.html` 截图（真实字幕，含斜体渲染）；`output/sample_tags_plus2.srt` 与原始 `sample_tags.srt` 的时间对照；`output/cli_run_log.txt` 运行记录；`output/shift_test_out.txt` 自测输出。
- **算法文字可直接改写进"时间平移"小节**：毫秒域统一表示 + 一次加法 + `from_ms` 还原；进位借位自动完成；两遍校验保证失败不产生半成品；SRT 写回选择 `raw` 的理由；HTML 用 `runs` 渲染与 `white-space: pre-wrap` 保留空格换行、HTML 转义防注入。
- 5 号如需更多运行输出截图，直接按第 3 节命令重跑即可复现。

## 8. 已知限制 / 可选扩展

- HTML 字号为**预览映射值**（1–7 → 12…48px，默认 5 号 = 28px），不等同播放器实际字号；
- SRT 写回固定 UTF-8 + LF，不提供 CRLF 选项（Windows 播放器一般兼容 LF）；
- SID 按原 `Subt::sid` 写出，不自动重编号；如删减字幕块需自行重排；
- 平移不会自动丢弃/截断越界字幕，而是整体报错（如需"提前并裁掉负时间字幕"可在此接口上另加策略）；
- 时间上限 9999:59:59,999（超过报错）；
- `--shift` 支持到毫秒精度（小数第 4 位四舍五入）。

## 9. 变更记录

- 新增 `shift.h`、`shift.cpp`、`main.cpp`、`shift_test.cpp`、`docs/member3.md`、`output/*`；
- 未修改 `common.h`、`lexer.cpp`、`parser.h`、`parser.cpp`：无契约变更，无需全组同步。
