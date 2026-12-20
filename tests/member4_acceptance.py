#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""4号成员独立验收脚本（Python 3.8+，仅用标准库）。

用途：
  1. 重新运行 lextest / parsertest / shifttest 三个内置自测；
  2. 重新运行 sample_tags.srt 与 subtitle.srt 的 --shift 2 整链；
  3. 独立解析生成的 SRT 与 HTML，不依赖 1/2/3 号的自测代码；
  4. 覆盖 3 号/4 号要求的边界与失败路径，检查退出码和“不产生半成品”；
  5. 输出 output/member4_test_summary.json 供 5 号报告引用。

运行前提：
  - 在仓库根目录或任意目录执行均可；
  - 已经按 docs/member4.md 编译出 build/ 下的四个 exe；
  - 若用 MinGW 动态链接，运行前把 MinGW 的 bin 加入 PATH。
"""

from __future__ import annotations

import json
import os
import platform
import re
import subprocess
import sys
from datetime import datetime
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
BUILD = ROOT / "build"
OUTPUT = ROOT / "output"
LOGS = OUTPUT / "logs"
EDGE = OUTPUT / "edge"
EXE = ".exe" if os.name == "nt" else ""

TIME_RE = re.compile(
    r"^(\d{2,}):(\d{2}):(\d{2}),(\d{3}) --> (\d{2,}):(\d{2}):(\d{2}),(\d{3})$"
)
TAG_RE = re.compile(r"<[^>]*>", re.S)
CARD_RE = re.compile(r'<li class="sub" id="sub-\d+">')


class Checks:
    def __init__(self):
        self.rows = []
        self.failed = 0

    def check(self, name, ok, detail=""):
        ok = bool(ok)
        if not ok:
            self.failed += 1
        self.rows.append(
            {"name": name, "status": "PASS" if ok else "FAIL", "detail": "" if ok else detail}
        )
        print(f"[{'PASS' if ok else 'FAIL'}] {name}")
        if detail and not ok:
            print(f"        {detail}")

    @property
    def passed(self):
        return len(self.rows) - self.failed


def to_ms(h, m, s, ms):
    return ((int(h) * 60 + int(m)) * 60 + int(s)) * 1000 + int(ms)


def parse_srt(path):
    """独立的最小 SRT 解析，只用于核对生成结果（不替代项目内部解析器）。"""
    data = path.read_text(encoding="utf-8")
    if data.startswith("\ufeff"):
        data = data[1:]
    data = data.replace("\r\n", "\n").replace("\r", "\n")
    lines = data.split("\n")
    blocks = []
    i = 0
    n = len(lines)
    while i < n:
        while i < n and lines[i].strip() == "":
            i += 1
        if i >= n:
            break
        sid_text = lines[i].strip()
        if not sid_text.isdigit():
            raise ValueError(f"{path}: 第 {i + 1} 行不是 SID: {sid_text!r}")
        i += 1
        if i >= n:
            raise ValueError(f"{path}: 缺少时间行")
        m = TIME_RE.match(lines[i].strip())
        if not m:
            raise ValueError(f"{path}: 第 {i + 1} 行时间行格式不对: {lines[i]!r}")
        g = m.groups()
        begin = to_ms(g[0], g[1], g[2], g[3])
        end = to_ms(g[4], g[5], g[6], g[7])
        i += 1
        body = []
        while i < n and lines[i].strip() != "":
            body.append(lines[i])
            i += 1
        blocks.append({"sid": int(sid_text), "begin": begin, "end": end, "body": "\n".join(body)})
    return blocks


def plain_body(body):
    """去掉 SRT 正文里的样式标签，保留正文空格/换行。"""
    return TAG_RE.sub("", body)


def write_text_lf(path, text):
    """固定写 LF，避免 Windows 文本模式把证据日志/摘要改成 CRLF。"""
    with open(path, "w", encoding="utf-8", newline="\n") as f:
        f.write(text)


def run_program(exe_name, args, log_name, timeout=300):
    exe = BUILD / f"{exe_name}{EXE}"
    args = [str(a) for a in args]
    log_path = LOGS / log_name
    display = [f"build/{exe_name}{EXE}"] + args
    if not exe.exists():
        text = f"missing executable: {exe}"
        write_text_lf(log_path, f"> {' '.join(display)}\nexit=127\n\n{text}\n")
        return 127, text
    try:
        proc = subprocess.run(
            [str(exe)] + args,
            cwd=str(ROOT),
            stdout=subprocess.PIPE,
            stderr=subprocess.STDOUT,
            text=True,
            encoding="utf-8",
            errors="replace",
            timeout=timeout,
        )
        code = proc.returncode
        text = proc.stdout or ""
    except subprocess.TimeoutExpired as e:
        code = 124
        text = f"TIMEOUT after {timeout}s\n{e}"
    except OSError as e:
        code = 126
        text = f"OSError: {e}"
    write_text_lf(log_path, f"> {' '.join(display)}\nexit={code}\n\n{text}\n")
    return code, text


def html_section(html, sid):
    m = re.search(r'<li class="sub" id="sub-%d">.*?</li>' % sid, html, re.S)
    return m.group(0) if m else ""


def rel(path):
    return path.relative_to(ROOT).as_posix()


def main():
    if hasattr(sys.stdout, "reconfigure"):
        sys.stdout.reconfigure(encoding="utf-8", errors="replace")

    LOGS.mkdir(parents=True, exist_ok=True)
    OUTPUT.mkdir(parents=True, exist_ok=True)
    EDGE.mkdir(parents=True, exist_ok=True)

    c = Checks()

    # ------------------------------------------------------------------
    # 1. 基线自测
    # ------------------------------------------------------------------
    print("\n== 1. 基线自测 ==")
    code, text = run_program("lextest", [], "lextest.txt")
    c.check("B1 lextest 退出码 0", code == 0, f"exit={code}")
    c.check(
        "B1 lextest 用例 3b 通过（序号行尾随空格）",
        "用例3b 序号行尾随空格: 通过" in text,
        text[-500:],
    )
    c.check(
        "B1 lextest 用例 5 通过（正文小于号与标签并存）",
        "用例5 正文小于号: 通过" in text,
        text[-500:],
    )
    c.check(
        "B1 lextest 文本无失败标记",
        "失败" not in text and "未按预期报错" not in text,
        text[-500:],
    )

    code, text = run_program("parsertest", [], "parsertest.txt")
    c.check("B2 parsertest 退出码 0", code == 0, f"exit={code}")
    c.check("B2 parsertest 34 项全过", "通过 34 项, 失败 0 项" in text)
    c.check("B2 parsertest PASS 行数=34 且无 FAIL", text.count("[PASS]") == 34 and "[FAIL]" not in text)

    code, text = run_program("shifttest", [], "shifttest.txt")
    c.check("B3 shifttest 退出码 0", code == 0, f"exit={code}")
    c.check("B3 shifttest 68 项全过", "通过 68 项, 失败 0 项" in text)
    c.check("B3 shifttest PASS 行数=68 且无 FAIL", text.count("[PASS]") == 68 and "[FAIL]" not in text)

    # ------------------------------------------------------------------
    # 2. 主链 +2s
    # ------------------------------------------------------------------
    print("\n== 2. 主链 +2s ==")
    sample_out = OUTPUT / "sample_tags_plus2.srt"
    sample_html = OUTPUT / "sample_tags_plus2.html"
    sub_out = OUTPUT / "subtitle_plus2.srt"
    sub_html = OUTPUT / "subtitle_plus2_preview.html"

    code, text = run_program(
        "srttool",
        ["sample_tags.srt", "--shift", "2", "-o", rel(sample_out), "--html", rel(sample_html)],
        "run_sample_plus2.txt",
    )
    c.check("M1 sample_tags +2s 退出码 0", code == 0, f"exit={code}")
    c.check("M1 sample_tags 解析 6 条/0 警告", "解析: 6 条字幕, 0 条语义警告" in text)
    c.check("M1 sample_tags 平移 +2000ms", "平移: +2.000 s (+2000 ms)" in text)
    c.check("M1 sample_tags 时间范围 03,000 -> 52,000", "时间范围: 00:00:03,000 -> 00:00:52,000" in text)
    c.check("M1 sample_tags 日志无语义警告", "[警告]" not in text)

    code, text = run_program(
        "srttool",
        ["subtitle.srt", "--shift", "2", "-o", rel(sub_out), "--html", rel(sub_html)],
        "run_subtitle_plus2.txt",
    )
    c.check("M2 subtitle +2s 退出码 0", code == 0, f"exit={code}")
    c.check("M2 subtitle 解析 1309 条/90 警告", "解析: 1309 条字幕, 90 条语义警告" in text)
    c.check("M2 subtitle 平移 +2000ms", "平移: +2.000 s (+2000 ms)" in text)
    c.check("M2 subtitle 时间范围 03,000 -> 01:54:06,900", "时间范围: 00:00:03,000 -> 01:54:06,900" in text)
    c.check("M2 subtitle 打印 90 条警告明细", len(re.findall(r"^\s*\[警告\]", text, re.M)) == 90)

    for src, dst, log_name in (
        (sample_out, None, "readback_sample_plus2.txt"),
        (sub_out, None, "readback_subtitle_plus2.txt"),
    ):
        code, text = run_program("parsertest", [rel(src)], log_name)
        if src == sample_out:
            c.check("R1 回读 sample 退出码 0", code == 0, f"exit={code}")
            c.check("R1 回读 sample 6 块/0 警告", "共 6 块, 0 条警告" in text)
            c.check("R1 回读 sample 分段不变量通过", "分段不变式" in text and "全部通过" in text)
        else:
            c.check("R2 回读 subtitle 退出码 0", code == 0, f"exit={code}")
            c.check("R2 回读 subtitle 1309 块/90 警告", "共 1309 块, 90 条警告" in text)
            c.check("R2 回读 subtitle 分段不变量通过", "分段不变式" in text and "全部通过" in text)

    # ------------------------------------------------------------------
    # 3. 独立核对 SRT（时间、SID、正文、换行与 BOM）
    # ------------------------------------------------------------------
    print("\n== 3. 独立核对 SRT ==")
    try:
        before_sample = parse_srt(ROOT / "sample_tags.srt")
        after_sample = parse_srt(sample_out)
        before_sub = parse_srt(ROOT / "subtitle.srt")
        after_sub = parse_srt(sub_out)
    except Exception as e:
        c.check("S0 独立解析 SRT", False, repr(e))
        before_sample = after_sample = before_sub = after_sub = []

    def check_shift(label, before, after, delta):
        c.check(f"{label} 块数一致", len(before) == len(after), f"{len(before)} != {len(after)}")
        c.check(f"{label} SID 序列一致", [b["sid"] for b in before] == [b["sid"] for b in after])
        if len(before) != len(after):
            return
        c.check(
            f"{label} 每条起止时间恰好 +{delta}ms",
            all(a["begin"] - b["begin"] == delta and a["end"] - b["end"] == delta for b, a in zip(before, after)),
        )
        c.check(
            f"{label} 去标签正文逐块一致",
            all(plain_body(a["body"]) == plain_body(b["body"]) for b, a in zip(before, after)),
        )

    check_shift("S1 sample_tags", before_sample, after_sample, 2000)
    check_shift("S2 subtitle", before_sub, after_sub, 2000)

    if after_sample:
        c.check("S1 sample 首块 = 03,000 → 27,000", after_sample[0]["begin"] == 3000 and after_sample[0]["end"] == 27000)
        c.check("S1 sample 末块终点 = 52,000", after_sample[-1]["end"] == 52000)
    if after_sub:
        c.check("S2 subtitle 首块起点 = 03,000", after_sub[0]["begin"] == 3000)
        c.check("S2 subtitle 末块终点 = 01:54:06,900", after_sub[-1]["end"] == 6846900)
        c.check("S2 SID21 时间倒挂仍保留", after_sub[21]["begin"] > after_sub[21]["end"])

    for label, path in (("S3 sample", sample_out), ("S4 subtitle", sub_out)):
        raw_bytes = path.read_bytes()
        try:
            raw_text = raw_bytes.decode("utf-8")
            utf8_ok = True
        except UnicodeDecodeError:
            raw_text = ""
            utf8_ok = False
        c.check(f"{label} 为合法 UTF-8 无 BOM", utf8_ok and not raw_bytes.startswith(b"\xef\xbb\xbf"))
        c.check(f"{label} 使用 LF 换行", b"\r" not in raw_bytes)
        c.check(
            f"{label} 文件末尾恰好一个换行",
            raw_text.endswith("\n") and not raw_text.endswith("\n\n"),
        )

    if sample_out.exists():
        sample_text = sample_out.read_text(encoding="utf-8")
        c.check(
            "S5 sample 写回标签规范化",
            "<color=red>default size red</fc>" in sample_text
            and "<font=3,color=red>sub\ntitle</fc> tag spans lines," in sample_text
            and "< color=red>" not in sample_text
            and "<font=3,\ncolor=red>" not in sample_text,
        )

    # ------------------------------------------------------------------
    # 4. 独立核对 HTML
    # ------------------------------------------------------------------
    print("\n== 4. 独立核对 HTML ==")
    if sample_html.exists() and sub_html.exists():
        hs = sample_html.read_text(encoding="utf-8")
        hb = sub_html.read_text(encoding="utf-8")

        c.check("H1 sample HTML 6 张卡片", len(CARD_RE.findall(hs)) == 6, str(len(CARD_RE.findall(hs))))
        c.check(
            "H1 sample HTML 页眉（条数/范围/平移/来源）",
            "6 条字幕" in hs
            and "00:00:03,000 → 00:00:52,000" in hs
            and "+2.000 s (+2000 ms)" in hs
            and "来源 <code>sample_tags.srt</code>" in hs,
        )
        c.check("H1 sample HTML 标题/页名", "<title>sample_tags.srt</title>" in hs and "<h1>sample_tags.srt</h1>" in hs)
        c.check("H1 HTML 使用 pre-wrap 保留空格换行", "white-space:pre-wrap" in hs)
        s0 = html_section(hs, 0)
        s2 = html_section(hs, 2)
        s3 = html_section(hs, 3)
        s4 = html_section(hs, 4)
        s5 = html_section(hs, 5)
        c.check(
            "H2 SID0 默认 5号/黑/非斜体",
            'font-size:28px;color:black">English subtitle by : Eduun</span>' in s0
            and "font-style:italic" not in s0,
        )
        c.check(
            "H3 SID2 先 18px 红，再 28px 默认黑",
            'font-size:18px;color:red">red big text</span>' in s2
            and 'font-size:28px;color:black"> and normal text</span>' in s2,
        )
        c.check(
            "H4 SID3 缺 font 用 5号、缺 color 用黑色",
            'font-size:28px;color:red">default size red</span>' in s3
            and 'font-size:14px;color:black">default black small</span>' in s3
            and 'font-size:28px;color:black">\nplain default line</span>' in s3,
        )
        c.check(
            "H5 SID4 跨行标签：sub/title 两行 18px 红",
            'font-size:18px;color:red">sub\ntitle</span>' in s4
            and 'font-size:28px;color:black"> tag spans lines,\ncontent newlines stay</span>' in s4,
        )
        c.check("H5 SID4 页面不显示标签文本", "&lt;font" not in s4 and "&lt;/fc" not in s4)
        c.check("H6 SID5 中文与全角标点无乱码", "第二块中文字幕，含全角标点：测试。" in s5)
        c.check("H7 sample 全页无原始标签文本", "&lt;font" not in hs and "&lt;/fc" not in hs)

        c.check("H8 subtitle HTML 1309 张卡片", len(CARD_RE.findall(hb)) == 1309, str(len(CARD_RE.findall(hb))))
        c.check(
            "H8 subtitle HTML 页眉（条数/范围/平移/来源）",
            "1309 条字幕" in hb
            and "00:00:03,000 → 01:54:06,900" in hb
            and "+2.000 s (+2000 ms)" in hb
            and "来源 <code>subtitle.srt</code>" in hb,
        )
        s21 = html_section(hb, 21)
        s26 = html_section(hb, 26)
        s1030 = html_section(hb, 1030)
        c.check("H9 SID21 显示时间倒挂红色提示", "结束时间不晚于开始时间" in s21 and 'class="warn"' in s21)
        c.check("H10 SID26 未闭合斜体自动闭合到块尾", "font-style:italic" in s26)
        c.check("H11 SID1030 完整斜体正常渲染", "font-style:italic" in s1030)
        c.check("H12 subtitle 全页无原始 i 标签文本", "&lt;i&gt;" not in hb and "&lt;/i&gt;" not in hb)
    else:
        c.check("H0 HTML 文件存在", False, f"{sample_html.exists()} / {sub_html.exists()}")

    # ------------------------------------------------------------------
    # 5. 边界与失败路径
    # ------------------------------------------------------------------
    print("\n== 5. 边界与失败路径 ==")
    edge_target = EDGE / "should_not_exist.srt"
    if edge_target.exists():
        edge_target.unlink()

    minus05 = EDGE / "sample_tags_minus0_5.srt"
    if minus05.exists():
        minus05.unlink()
    code, text = run_program(
        "srttool",
        ["sample_tags.srt", "--shift", "-0.5", "-o", rel(minus05)],
        "edge_minus0_5.txt",
    )
    c.check("E1 --shift -0.5 退出码 0", code == 0, f"exit={code}")
    if minus05.exists():
        b = parse_srt(minus05)
        c.check(
            "E1 提前 0.5s 生效且正文不变",
            len(b) == len(before_sample)
            and b[0]["begin"] == 500
            and b[0]["end"] == 24500
            and all(
                x["begin"] == y["begin"] - 500 and x["end"] == y["end"] - 500
                for y, x in zip(before_sample, b)
            )
            and all(plain_body(x["body"]) == plain_body(y["body"]) for y, x in zip(before_sample, b)),
        )
    else:
        c.check("E1 输出文件存在", False, "output/edge/sample_tags_minus0_5.srt 不存在")

    code, text = run_program(
        "srttool",
        ["sample_tags.srt", "--shift", "-3", "-o", rel(edge_target)],
        "edge_minus3.txt",
    )
    c.check("E2 --shift -3 退出码 1", code == 1, f"exit={code}")
    c.check("E2 报平移失败且指向 SID 0", "平移失败" in text and "SID 0" in text)
    c.check("E2 不产生半成品输出", not edge_target.exists(), "output/edge/should_not_exist.srt 仍然存在")

    strip_out = EDGE / "sample_tags_plain.srt"
    if strip_out.exists():
        strip_out.unlink()
    code, text = run_program(
        "srttool",
        ["sample_tags.srt", "--strip-tags", "-o", rel(strip_out)],
        "edge_strip_tags.txt",
    )
    c.check("E3 --strip-tags 退出码 0", code == 0, f"exit={code}")
    if strip_out.exists():
        raw = strip_out.read_text(encoding="utf-8")
        blocks = parse_srt(strip_out)
        c.check("E3 输出不含 '<' 标签字符", "<" not in raw)
        c.check(
            "E3 去标签正文与原 content 一致",
            len(blocks) == len(before_sample)
            and all(plain_body(b["body"]) == plain_body(o["body"]) for b, o in zip(before_sample, blocks)),
        )
    else:
        c.check("E3 输出文件存在", False, "output/edge/sample_tags_plain.srt 不存在")

    plus250 = EDGE / "sample_tags_plus250ms.srt"
    if plus250.exists():
        plus250.unlink()
    code, text = run_program(
        "srttool",
        ["sample_tags.srt", "--shift-ms", "250", "-o", rel(plus250)],
        "edge_plus250ms.txt",
    )
    c.check("E4 --shift-ms 250 退出码 0", code == 0, f"exit={code}")
    if plus250.exists():
        b = parse_srt(plus250)
        c.check(
            "E4 每块起止时间 +250ms",
            len(b) == len(before_sample)
            and all(
                x["begin"] == y["begin"] + 250 and x["end"] == y["end"] + 250
                for y, x in zip(before_sample, b)
            ),
        )
        c.check("E4 首块 = 01,250 → 25,250", b[0]["begin"] == 1250 and b[0]["end"] == 25250)
    else:
        c.check("E4 输出文件存在", False, "output/edge/sample_tags_plus250ms.srt 不存在")

    bad_shift_out = EDGE / "bad_shift.srt"
    if bad_shift_out.exists():
        bad_shift_out.unlink()
    code, text = run_program(
        "srttool",
        ["sample_tags.srt", "--shift", "abc", "-o", rel(bad_shift_out)],
        "edge_bad_shift.txt",
    )
    c.check("E5 --shift abc 退出码 2", code == 2, f"exit={code}")
    c.check("E5 参数错误信息", "参数错误" in text and "合法秒数" in text)
    c.check("E5 不产生输出文件", not bad_shift_out.exists())

    both_out = EDGE / "both_shifts.srt"
    if both_out.exists():
        both_out.unlink()
    code, text = run_program(
        "srttool",
        ["sample_tags.srt", "--shift", "2", "--shift-ms", "1000", "-o", rel(both_out)],
        "edge_both_shifts.txt",
    )
    c.check("E6 --shift 与 --shift-ms 同用退出码 2", code == 2, f"exit={code}")
    c.check("E6 给出互斥错误", "只能指定一个" in text)
    c.check("E6 不产生输出文件", not both_out.exists())

    code, text = run_program("srttool", ["sample_tags.srt"], "edge_no_output.txt")
    c.check("E7 缺 -o/--html 退出码 2", code == 2, f"exit={code}")
    c.check("E7 提示至少指定输出", "至少要指定" in text)

    code, text = run_program("srttool", ["--help"], "edge_help.txt")
    c.check("E8 --help 退出码 0", code == 0, f"exit={code}")
    c.check("E8 打印用法", "用法:" in text and "srttool" in text)

    missing_out = EDGE / "missing_input_out.srt"
    if missing_out.exists():
        missing_out.unlink()
    code, text = run_program(
        "srttool",
        ["no_such.srt", "--shift", "2", "-o", rel(missing_out)],
        "edge_missing_input.txt",
    )
    c.check("E9 输入不存在退出码 1", code == 1, f"exit={code}")
    c.check("E9 报读取失败", "读取失败" in text)
    c.check("E9 不产生输出文件", not missing_out.exists())

    bad_start = EDGE / "bad_start.srt"
    write_text_lf(bad_start, "00:00:01,000 --> 00:00:05,000\nx\n")
    bad_start_out = EDGE / "bad_start_out.srt"
    if bad_start_out.exists():
        bad_start_out.unlink()
    code, text = run_program(
        "srttool",
        [rel(bad_start), "--shift", "2", "-o", rel(bad_start_out)],
        "edge_bad_structure.txt",
    )
    c.check("E10 结构错误退出码 1", code == 1, f"exit={code}")
    c.check("E10 报语法错误并给出第 1 行", "语法错误" in text and "第 1 行" in text)
    c.check("E10 不产生输出文件", not bad_start_out.exists())

    unclosed = EDGE / "unclosed_tag.srt"
    write_text_lf(unclosed, "0\n00:00:01,000 --> 00:00:05,000\n<font=3\n")
    unclosed_out = EDGE / "unclosed_tag_out.srt"
    if unclosed_out.exists():
        unclosed_out.unlink()
    code, text = run_program(
        "srttool",
        [rel(unclosed), "--shift", "2", "-o", rel(unclosed_out)],
        "edge_unclosed_tag.txt",
    )
    c.check("E11 词法错误退出码 1", code == 1, f"exit={code}")
    c.check("E11 报词法错误并给出第 3 行", "词法错误" in text and "第 3 行" in text)
    c.check("E11 不产生输出文件", not unclosed_out.exists())

    zh_in = EDGE / "中文样例.srt"
    write_text_lf(zh_in, (ROOT / "sample_tags.srt").read_text(encoding="utf-8"))
    zh_out = EDGE / "中文输出.srt"
    zh_html = EDGE / "中文预览.html"
    for p in (zh_out, zh_html):
        if p.exists():
            p.unlink()
    code, text = run_program(
        "srttool",
        [rel(zh_in), "--shift", "2", "--title", "选做样例 · 整体延后 2 秒", "-o", rel(zh_out), "--html", rel(zh_html)],
        "edge_chinese.txt",
    )
    c.check("E12 中文路径/标题退出码 0", code == 0, f"exit={code}")
    if zh_html.exists() and zh_out.exists():
        zh_html_text = zh_html.read_text(encoding="utf-8")
        zh_blocks = parse_srt(zh_out)
        c.check(
            "E12 中文标题与来源名无乱码",
            "<title>选做样例 · 整体延后 2 秒</title>" in zh_html_text
            and "<h1>选做样例 · 整体延后 2 秒</h1>" in zh_html_text
            and "来源 <code>中文样例.srt</code>" in zh_html_text
            and "\ufffd" not in zh_html_text,
        )
        c.check(
            "E12 中文输入内容与 +2s 正常",
            len(zh_blocks) == 6
            and all(
                x["begin"] == y["begin"] + 2000 and x["end"] == y["end"] + 2000
                for y, x in zip(before_sample, zh_blocks)
            )
            and "第二块中文字幕，含全角标点：测试。" in zh_out.read_text(encoding="utf-8"),
        )
    else:
        c.check("E12 中文输出文件存在", False, f"{zh_out.exists()} / {zh_html.exists()}")

    empty_in = EDGE / "empty.srt"
    empty_in.write_bytes(b"")
    empty_out = EDGE / "empty_out.srt"
    empty_html = EDGE / "empty_out.html"
    for p in (empty_out, empty_html):
        if p.exists():
            p.unlink()
    code, text = run_program(
        "srttool",
        [rel(empty_in), "--shift", "2", "-o", rel(empty_out), "--html", rel(empty_html)],
        "edge_empty.txt",
    )
    c.check("E13 空输入退出码 0", code == 0, f"exit={code}")
    c.check("E13 空输入产 0 条字幕", "解析: 0 条字幕, 0 条语义警告" in text)
    if empty_out.exists() and empty_html.exists():
        empty_html_text = empty_html.read_text(encoding="utf-8")
        c.check("E13 空 SRT 为 0 字节", empty_out.stat().st_size == 0)
        c.check("E13 空 HTML 合法且 0 张卡片", len(CARD_RE.findall(empty_html_text)) == 0 and "0 条字幕" in empty_html_text)
    else:
        c.check("E13 空输入输出文件存在", False, f"{empty_out.exists()} / {empty_html.exists()}")

    # ------------------------------------------------------------------
    # 6. 汇总
    # ------------------------------------------------------------------
    summary = {
        "generated_at": datetime.now().astimezone().isoformat(timespec="seconds"),
        "root": ".",
        "python": platform.python_version(),
        "platform": platform.platform(),
        "total": len(c.rows),
        "passed": c.passed,
        "failed": c.failed,
        "checks": c.rows,
    }
    summary_path = OUTPUT / "member4_test_summary.json"
    write_text_lf(summary_path, json.dumps(summary, ensure_ascii=False, indent=2) + "\n")

    log_groups = [
        ("基线自测", ("B",)),
        ("主链与回读", ("M", "R")),
        ("SRT 独立核对", ("S",)),
        ("HTML 独立核对", ("H",)),
        ("边界与失败路径", ("E",)),
    ]
    log_lines = [
        "4号成员独立验收输出",
        f"生成时间: {summary['generated_at']}",
        f"Python: {summary['python']}  平台: {summary['platform']}",
        f"检查项: {len(c.rows)}  通过: {c.passed}  失败: {c.failed}",
        "",
    ]
    for title, prefixes in log_groups:
        log_lines.append(f"== {title} ==")
        for row in c.rows:
            if not row["name"].startswith(prefixes):
                continue
            line = f"[{row['status']}] {row['name']}"
            if row["detail"] and row["status"] == "FAIL":
                line += f"\n        {row['detail']}"
            log_lines.append(line)
        log_lines.append("")
    log_lines.append("结果: " + ("PASS" if c.failed == 0 else "FAIL"))
    write_text_lf(LOGS / "member4_acceptance.txt", "\n".join(log_lines) + "\n")

    print("\n== 汇总 ==")
    print(f"检查项: {len(c.rows)}  通过: {c.passed}  失败: {c.failed}")
    print(f"摘要: {rel(summary_path)}")
    print("结果: " + ("PASS" if c.failed == 0 else "FAIL"))
    return 0 if c.failed == 0 else 1


if __name__ == "__main__":
    sys.exit(main())
