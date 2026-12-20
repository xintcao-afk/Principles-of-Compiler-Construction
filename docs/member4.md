# 4号交付说明：运行、验收与测试材料

> 对应分工：**4号 —— 运行与测试**
> 负责：按命令运行完整程序，验证整体推迟 2 秒、多行正文、默认样式和跨行标签；把报错发给对应负责人；把平移前后的字幕、预览截图和测试结果交给 5 号。
> 基线：main 分支 `79e1624`（含正文小于号修复）
> 测试日期：2026-12-20
> **结论：C++17 独立验收程序 100/100 通过；未发现 1/2/3 号代码缺陷；未改动 `common.h` 及 1/2/3 号源码。**

## 0. 交付物

| 文件/目录 | 说明 |
|---|---|
| `output/sample_tags_plus2.srt` | 选做样例整体延后 2 秒后的 SRT（保留规范化标签） |
| `output/sample_tags_plus2.html` | 选做样例的 HTML 样式预览（6 张卡片） |
| `output/subtitle_plus2.srt` | 真实字幕整体延后 2 秒后的 SRT（1309 条） |
| `output/subtitle_plus2_preview.html` | 真实字幕的 HTML 样式预览（1309 张卡片） |
| `output/screenshots/` | 4 张预览截图（见第 8 节） |
| `output/logs/` | 编译、基线自测、主链运行、回读和边界用例日志 |
| `output/edge/` | 边界用例产物和临时输入（中文样例、空文件、坏结构样例等） |
| `output/member4_test_summary.json` | 独立验收程序的机器可读结果（100 项） |
| `output/logs/member4_acceptance.txt` | 独立验收程序的文本汇总 |
| `tests/member4_acceptance.cpp` | 4 号独立验收程序（C++17，无第三方依赖） |
| `docs/member4.md` | 本文档 |

平移前的原件是仓库根目录的 `sample_tags.srt` 和 `subtitle.srt`，本次测试没有修改它们。

## 1. 测试环境

| 项目 | 版本/说明 |
|---|---|
| 操作系统 | Windows 11（10.0.26200） |
| 编译器 | MinGW-w64 UCRT，`g++ (MinGW-W64 x86_64-ucrt-posix-seh, built by Brecht Sanders, r3) 16.2.0` |
| C++ 标准 | C++17 |
| 浏览器 | Microsoft Edge 159.0.4402.55（无头模式截图） |
| 截图工具 | `puppeteer-core 26.2.0` + 系统 Edge |
| 独立验收程序 | C++17，与主程序同用 MinGW g++ 16.2.0 编译 |
| 本地基线提交 | `79e1624` |

本次实测走的是 g++ 这条编译路线；仓库里给 MSVC 的 `/utf-8`、`/EHsc` 命令本次没有在 MSVC 上复跑。独立验收程序同样使用 C++17 实现。

### 1.1 本机环境问题（非项目代码缺陷）

本机 Windows 用户目录含中文。MinGW 工具链如果放在含中文的用户目录下，`g++` 能启动，但链接阶段会把库路径转成乱码，表现为找不到 `crt2.o`、`-lstdc++` 等。处理办法：

- 把 MinGW 工具链放到**纯 ASCII 路径**下；
- 通过一个 ASCII 路径的目录联接访问仓库，例如 `mklink /J C:\work <仓库路径>`；
- 重新打开命令行，让 `PATH` 指向工具链的 `bin` 目录。

处理后四个入口程序和验收程序均编译成功，编译输出 `-Wall -Wextra` 没有 warning。运行编译出的 exe 时，需要保证 MinGW 的 `bin` 在 `PATH` 中（动态链接库依赖）；正式命令行测试和中文输入/输出路径测试均通过。

## 2. 编译

在仓库根目录执行（本次实测的编译命令）：

```bash
g++ -std=c++17 -Wall -Wextra -DLEXER_NO_MAIN lexer.cpp parser.cpp shift.cpp main.cpp -o build/srttool.exe
g++ -std=c++17 -Wall -Wextra -DLEXER_NO_MAIN lexer.cpp parser.cpp shift.cpp shift_test.cpp -o build/shifttest.exe
g++ -std=c++17 -Wall -Wextra -DLEXER_NO_MAIN lexer.cpp parser.cpp parser_test.cpp -o build/parsertest.exe
g++ -std=c++17 -Wall -Wextra lexer.cpp -o build/lextest.exe
g++ -std=c++17 -Wall -Wextra tests/member4_acceptance.cpp -o build/member4_acceptance.exe
```

要点：

- 与 1、2 号联编必须带 `-DLEXER_NO_MAIN`，否则 `lexer.cpp` 自带的 `main` 会与测试/主程序的 `main` 重定义；
- `main.cpp`、`parser_test.cpp`、`shift_test.cpp` 各有独立 `main`，一次只能选一个与 `lexer.cpp parser.cpp shift.cpp` 链接；
- `main.cpp` 里的 `common.h` 必须放在 `<windows.h>` 之前（Windows 的 `TEXT` 宏会破坏 `TokenType::TEXT`），现有源码已满足；
- 四个入口 exe 与验收程序均编译成功，日志见 `output/logs/compile_gcc.txt`。

MSVC 的对应命令见 3 号文档：`/std:c++17 /EHsc /utf-8 /DLEXER_NO_MAIN`，本次未复跑；验收程序编译时加 `/std:c++17 /EHsc /utf-8` 即可，不需要 `-DLEXER_NO_MAIN`。

## 3. 复跑命令

```bat
build\lextest.exe
build\parsertest.exe
build\shifttest.exe

build\srttool.exe sample_tags.srt --shift 2 -o output\sample_tags_plus2.srt --html output\sample_tags_plus2.html
build\srttool.exe subtitle.srt --shift 2 -o output\subtitle_plus2.srt --html output\subtitle_plus2_preview.html
```

正式取证时不要给 `subtitle.srt` 的命令加 `-q`，否则日志里看不到 90 条警告明细；`-q` 只适合快速复跑。

Windows 传统控制台如果中文显示乱码，先执行 `chcp 65001 >nul` 切到 UTF-8；程序写出的日志和 HTML 都是 UTF-8，建议用 VS Code 或支持 UTF-8 的编辑器查看。

然后再跑独立验收程序（会重新生成自测/主链/边界日志，并重做主链产物）：

```bat
g++ -std=c++17 -Wall -Wextra tests\member4_acceptance.cpp -o build\member4_acceptance.exe
build\member4_acceptance.exe
```

程序要求已经编译出 `build/` 下的四个入口 exe 和 `build\member4_acceptance.exe`；它会在仓库根目录运行被验收程序，并生成或覆盖 `output/logs/`、`output/edge/`、`output/sample_tags_plus2.*`、`output/subtitle_plus2.*`、`output/member4_test_summary.json`。

## 4. 结果总览

### 4.1 三个内置自测

| 程序 | 结果 |
|---|---|
| `lextest.exe`（无参数） | 6 个用例全部正常；用例 3b 显示“通过”，用例 5 显示“正文小于号: 通过” |
| `parsertest.exe`（无参数） | 通过 34 项，失败 0 项 |
| `shifttest.exe`（无参数） | 通过 68 项，失败 0 项 |

`lextest.exe` 是打印式自测，即使用例失败也可能返回 0，因此验收时看的是文本，而不是只看退出码。

### 4.2 独立验收程序

| 类别 | 检查项 |
|---|---:|
| 基线自测（B） | 10 |
| 主链 +2s（M） | 10 |
| 回读（R） | 6 |
| SRT 独立核对（S） | 20 |
| HTML 独立核对（H） | 17 |
| 边界与失败路径（E） | 37 |
| **合计** | **100 项，通过 100，失败 0** |

- 完整逐项输出：`output/logs/member4_acceptance.txt`
- 机器可读结果：`output/member4_test_summary.json`
- 独立程序：`tests/member4_acceptance.cpp`

## 5. 需求验收：V1–V8

| 编号 | 需求 | 实测结果 | 证据 |
|---|---|---|---|
| V1 | 整体延后 2 秒（样例） | 6 条/0 警告；`+2.000 s (+2000 ms)`；首块 `00:00:03,000 → 00:00:27,000`，末块终点 `00:00:52,000`；6 块起止全部恰好 `+2000ms`；HTML 6 张卡片、页眉显示平移量 | `run_sample_plus2.txt`、`sample_tags_plus2.srt`、`sample_tags_plus2.html`、`sample_tags_plus2.png` |
| V2 | 整体延后 2 秒（真实） | 1309 条/90 警告；范围 `00:00:03,000 → 01:54:06,900`；1309 条起止全部恰好 `+2000ms`；HTML 1309 张卡片、页眉同范围 | `run_subtitle_plus2.txt`、`subtitle_plus2.srt`、`subtitle_plus2_preview.html`、`subtitle_plus2_header.png` |
| V3 | 多行正文与空格 | 样例 SID3 三行正文、SID4 的 `sub`/`title` 两行都在；行序和空格保留；HTML 用 `white-space: pre-wrap` 按行显示，没有挤成一行 | 两份样例 SRT 对照、`sample_tags_plus2.html`、`sample_tags_plus2.png` |
| V4 | 默认样式 | SID0/1/5 为默认 5 号（HTML 28px）、黑色、非斜体；SID3 省略 font 时为 5 号红字，省略 color 时为 2 号黑字；SID2 为 3 号红字后接默认样式 | `sample_tags_plus2.html`、`sample_tags_plus2.png`、独立程序 H2/H3/H4 |
| V5 | 跨行标签 | SID4 的 `<font=3,` 与 `color=red>` 分两行输入，解析后 `sub`/`title` 两行均为 3 号红字（18px）；页面不出现 `<font...>` 标签文本；SRT 写回标签规范化为一行，正文换行保留 | `sample_tags_plus2.srt`、`sample_tags_plus2.html`、`sample_tags_plus2.png`、独立程序 H5 |
| V6 | 真实字幕的容错与斜体 | SID21 保留时间倒挂并显示红色“结束时间不晚于开始时间”，程序不中断；SID26 的未闭合 `<i>` 自动闭合到块尾；SID1030 的完整 `<i>...</i>` 显示为斜体；警告共 90 条 = 1 条时间倒挂 + 82 条孤立闭合斜体 + 7 条未闭合斜体 | `run_subtitle_plus2.txt`、`parsertest subtitle.srt`、`subtitle_sid21_warning.png`、`subtitle_italic_sid1030.png` |
| V7 | UTF-8 与中文 | SID5 中文全角标点正常；中文输入文件名、中文 `--title`、中文输出路径均正常，HTML 标题、页眉来源名无乱码 | `sample_tags_plus2.srt`、`sample_tags_plus2.html`、`sample_tags_plus2.png`、`edge_chinese.txt`、`output/edge/中文预览.html` |
| V8 | 回读无数据丢失 | 平移后 SRT 再经 `parsertest` 回读：样例 6 块/0 警告，真实字幕 1309 块/90 警告；`runs` 拼接仍等于 `content`；逐块 `begin/end`、SID、正文/标签数据核对一致 | `readback_sample_plus2.txt`、`readback_subtitle_plus2.txt`、独立程序 S1–S5/H 系列 |

额外核对（独立程序完成，不依赖 1/2/3 号自测）：

- 两份输出 SRT 都是 UTF-8 无 BOM、LF 换行、文件末尾恰好一个换行；
- 真实字幕的 SID21 倒挂仍保留，没有被“修正常”；
- 独立解析 SRT 后，1309 块去标签正文与原文件逐块一致；
- 真实字幕 90 条警告明细在 `run_subtitle_plus2.txt` 中逐条可见。

## 6. 边界与失败路径

| 用例 | 操作/命令要点 | 实测结果 |
|---|---|---|
| E1 | `--shift -0.5` | 退出码 0；首块 `00:00:00,500 → 00:00:24,500`；6 块全部 `-500ms`，正文不变 |
| E2 | `--shift -3 -o output/edge/should_not_exist.srt` | 退出码 1，报“平移失败”并指向 SID0；目标文件不存在，没有半成品 |
| E3 | `--strip-tags` | 退出码 0；6 条纯文本，不含 `<` 标签字符；正文与要求去标签后的内容一致，换行仍在 |
| E4 | `--shift-ms 250` | 退出码 0；6 块起止全部 `+250ms`；首块 `00:00:01,250 → 00:00:25,250` |
| E5 | `--shift abc` | 退出码 2；报参数错误；不产生输出 |
| E6 | 同时给 `--shift 2` 和 `--shift-ms 1000` | 退出码 2；提示两者只能指定一个；不产生输出 |
| E7 | 只给输入文件，缺 `-o`/`--html` | 退出码 2；提示至少要指定一种输出 |
| E8 | `--help` | 退出码 0；打印完整用法 |
| E9 | 输入文件不存在 | 退出码 1；报读取失败；不产生输出 |
| E10 | 文件以时间行开头、缺 SID 的结构错误 | 退出码 1；报语法错误并给出行号（第 1 行）；不产生输出 |
| E11 | 字号标签 `<font=3` 缺少 `>` | 退出码 1；报词法错误并给出行号（第 3 行）；不产生输出 |
| E12 | 中文输入文件名 + 中文 `--title` + 中文输出路径 | 退出码 0；HTML `<title>`/`<h1>` 与来源名正确，中文正文正常，无替换字符 |
| E13 | 空输入文件 | 退出码 0；解析 0 条字幕；生成 0 字节 SRT 和 0 张卡片的合法 HTML |

失败用例的输入和日志已保留在 `output/edge/` 与 `output/logs/edge_*.txt`，可以重新运行验收程序复跑。结论：语义警告按既定策略不中断；结构/词法/平移/参数/IO 错误按退出码约定返回；失败路径不写出半成品。

## 7. 问题清单与处理

### 7.1 代码缺陷

**0 条。** 本次没有发现 1 号词法、2 号语法/语义、3 号平移/写回/预览的功能缺陷，不需要向 1/2/3 号提交返工项。

### 7.2 环境问题（已规避，非仓库代码问题）

本机 MinGW 位于含中文的用户目录时，`g++` 链接阶段会出现库路径乱码并找不到 `crt2.o`/`-lstdc++`，属于工具链路径问题。已将工具链放到纯 ASCII 路径并通过 ASCII 目录联接访问仓库，编译、运行、验收均通过。详见第 1.1 节。

### 7.3 待确认项：是否拆 IO 模块

README 第 7 节原先写 4 号“把 `read_file_lines` 移进 IO 模块”，3 号文档则明确 `main.cpp` 已是可运行的整链入口、可直接采用。本次按“先保证整链验收”的原则没有拆 IO，`read_file_lines` 仍在 `lexer.cpp`，`main.cpp` 直接调用，接口和程序行为不受影响。如果老师明确要求 4 号必须持有独立 IO 模块，建议在本次验收基线之上单独做一轮：

1. 新建 `io.h` / `io.cpp`，把 `read_file_lines` 从 `lexer.cpp` 移出；
2. 调整 `common.h` 声明与各入口的 include/链接（`lextest`、`parsertest`、`shifttest` 也要重新链接）；
3. 因为改动 `common.h`，先按仓库约定通知全组；
4. 单独提交，重新运行本报告的 100 项验收。

本次没有动 `common.h`、`lexer.cpp`、`parser.h`、`parser.cpp`、`shift.h`、`shift.cpp`、`main.cpp`、`parser_test.cpp`、`shift_test.cpp`。

## 8. 预览截图

4 张截图都是用系统 Edge 无头浏览器打开**实际生成的 HTML**（不是手绘示意图），宽度 1280px：

| 文件 | 内容 |
|---|---|
| `output/screenshots/sample_tags_plus2.png` | 样例页眉 + 6 张卡片；可见默认黑字、红字、默认字号回退、多行正文、跨行标签、中文 |
| `output/screenshots/subtitle_plus2_header.png` | 真实字幕页眉：1309 条、时间范围、`+2.000 s`；下方前几张卡片 |
| `output/screenshots/subtitle_sid21_warning.png` | SID21 时间倒挂红色提示，以及上下文卡片 |
| `output/screenshots/subtitle_italic_sid1030.png` | SID1030 完整斜体样例，以及上下文卡片 |

## 9. 给 5 号的报告素材

### 9.1 可直接引用的数据

- 选做样例：6 条字幕、0 条警告；平移 2 秒后范围 `00:00:03,000 → 00:00:52,000`；
- 真实字幕：1309 条、90 条警告（1 条时间倒挂 + 82 条孤立闭合斜体 + 7 条未闭合斜体）；平移 2 秒后范围 `00:00:03,000 → 01:54:06,900`；
- 自测：`parsertest` 34/34、`shifttest` 68/68；`lextest` 6 个打印式用例全部正常；
- 4 号独立验收：100/100 通过，0 个代码缺陷；
- 真实字幕 1309 条平移后每条起止时间都恰好 `+2000ms`，正文、SID、`runs` 和标签经回读核对无丢失。

### 9.2 可直接使用的文件

- 平移前：仓库根目录 `sample_tags.srt`、`subtitle.srt`；
- 平移后：`output/sample_tags_plus2.srt`、`output/subtitle_plus2.srt`；
- 预览：`output/sample_tags_plus2.html`、`output/subtitle_plus2_preview.html`；
- 截图：第 8 节的 4 张；
- 日志：`output/logs/`；机器结果：`output/member4_test_summary.json`；
- 说明：本文档；复跑程序：`tests/member4_acceptance.cpp`。

### 9.3 建议的报告图表

- “需求—验收—证据”表：可直接取本文第 5 节 V1–V8；
- 选做样例截图：`sample_tags_plus2.png`，展示默认样式、缺省属性回退、跨行标签和多行正文；
- 真实字幕截图：`subtitle_plus2_header.png` 展示规模和时间范围；`subtitle_sid21_warning.png` 展示语义警告不中断；`subtitle_italic_sid1030.png` 展示斜体；
- 平移前后时间对照：样例首块 `00:00:01,000 → 00:00:03,000`、末块结束 `00:00:50,000 → 00:00:52,000`；真实字幕首块起点 `00:00:01,000 → 00:00:03,000`；
- 测试结果表：第 4.1/4.2 节。

## 10. 已知限制与注意事项

- 90 条语义警告来自真实字幕本身（SID21 时间倒挂、孤立/未闭合斜体）；按要求“记警告并保留记录”，不是程序错误；
- HTML 字号是预览映射值（1–7 号对应 12/14/18/22/28/36/48px），不等同播放器实际字号；
- SRT 写回固定 UTF-8 无 BOM + LF；源真实字幕是 CRLF，这是 3 号文档写明的规范化行为；
- SID 按原序号写出，不重排；`--shift` 平移失败时整批不写回，不自动裁剪负时间字幕；
- 独立验收程序需要 C++17 编译器和已编译的 `build/` 程序；它不替代 1/2/3 号内置自测，而是独立的生成物黑盒核对；程序本身不依赖第三方库；
- `output/member4_test_summary.json` 每次运行验收程序都会更新生成时间，这是正常现象。

## 11. 本次变更记录

- 新增：`tests/member4_acceptance.cpp`（C++17 独立验收程序）；
- 删除：旧的独立验收脚本（已由 C++17 程序替代）；
- 新增：`docs/member4.md`（本文档）；
- 新增：`.gitattributes`（`output/**` 按 LF 保存/检出，`*.png` 保持二进制）；
- 新增：`output/` 下平移后字幕、HTML 预览、4 张截图、日志、边界用例产物和测试汇总；
- 同步更新：README 第 7 节 4 号状态与第 11 节 4 号交付说明；
- 未改动：`common.h`、`lexer.cpp`、`parser.h`、`parser.cpp`、`shift.h`、`shift.cpp`、`main.cpp` 及各内置自测源文件。
