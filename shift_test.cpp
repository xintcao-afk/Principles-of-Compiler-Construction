// ============================================================
// shift_test.cpp —— 3号 自测（时间平移 / SRT 写回 / HTML 预览 / 整链联调）
// 编译（与 1、2 号联编）:
//   g++ -std=c++17 -Wall -Wextra -DLEXER_NO_MAIN lexer.cpp parser.cpp shift.cpp shift_test.cpp -o shifttest
//   MSVC: cl /std:c++17 /EHsc /utf-8 /DLEXER_NO_MAIN lexer.cpp parser.cpp shift.cpp shift_test.cpp /Fe:shifttest.exe
// 运行: ./shifttest   （需在含 sample_tags.srt / subtitle.srt 的目录下执行）
// ============================================================
#include <algorithm>
#include <iostream>
#include <string>
#include <vector>

#include "common.h"
#include "parser.h"
#include "shift.h"

namespace {

int g_pass = 0;
int g_fail = 0;

void check(const std::string& name, bool ok) {
    if (ok) {
        ++g_pass;
        std::cout << "[PASS] " << name << "\n";
    } else {
        ++g_fail;
        std::cout << "[FAIL] " << name << "\n";
    }
}

Time mk(int h, int m, int s, int ms) {
    Time t;
    t.hour = h; t.minute = m; t.second = s; t.msecond = ms;
    return t;
}

bool same_time(const Time& a, const Time& b) {
    return a.hour == b.hour && a.minute == b.minute &&
           a.second == b.second && a.msecond == b.msecond;
}

bool same_runs(const std::vector<StyleRun>& a, const std::vector<StyleRun>& b) {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i) {
        if (a[i].text != b[i].text || a[i].font_size != b[i].font_size ||
            a[i].color != b[i].color || a[i].italic != b[i].italic) return false;
    }
    return true;
}

bool same_subt(const Subt& a, const Subt& b) {
    return a.sid == b.sid && same_time(a.begin, b.begin) && same_time(a.end, b.end) &&
           a.content == b.content && a.runs.size() == b.runs.size() &&
           same_runs(a.runs, b.runs) && a.raw == b.raw;
}

// 整链: 文件 -> Token -> Subt
ParseResult load_pipeline(const std::string& path) {
    std::vector<std::string> lines = read_file_lines(path);
    std::vector<Token> tokens = lex(lines);
    return parse(tokens);
}

bool contains(const std::string& s, const std::string& needle) {
    return s.find(needle) != std::string::npos;
}

size_t count_occurrences(const std::string& s, const std::string& needle) {
    size_t n = 0, pos = 0;
    while ((pos = s.find(needle, pos)) != std::string::npos) {
        ++n;
        pos += needle.size();
    }
    return n;
}

void test_parse_shift_seconds() {
    std::cout << "\n== T01 parse_shift_seconds ==\n";
    long long v = 12345;
    check("T01 '2' -> 2000", parse_shift_seconds("2", v) && v == 2000);
    v = 12345;
    check("T01 '-1.5' -> -1500", parse_shift_seconds("-1.5", v) && v == -1500);
    check("T01 '+0.25' -> 250", parse_shift_seconds("+0.25", v) && v == 250);
    check("T01 '0.0004' -> 0（舍）", parse_shift_seconds("0.0004", v) && v == 0);
    check("T01 '0.0005' -> 1（入）", parse_shift_seconds("0.0005", v) && v == 1);
    check("T01 '1.9999' -> 2000（进位）", parse_shift_seconds("1.9999", v) && v == 2000);
    check("T01 '0' -> 0", parse_shift_seconds("0", v) && v == 0);

    bool ok = true;
    const char* bad[] = {"", "+", "-", "abc", "1.", ".5", "1e3", " 2", "2 ", "1.2.3", "--1"};
    for (const char* s : bad) {
        long long tmp = 777;
        if (parse_shift_seconds(s, tmp) || tmp != 777) ok = false;
    }
    check("T01 非法写法全部拒绝且不改 out_ms", ok);
    check("T01 超出上限拒绝", !parse_shift_seconds("100000000", v));
}

void test_time_and_format() {
    std::cout << "\n== T02 毫秒域进位 / format_srt_time ==\n";
    check("T02 00:00:00,000 格式化", format_srt_time(mk(0, 0, 0, 0)) == "00:00:00,000");
    check("T02 01:02:03,004 格式化", format_srt_time(mk(1, 2, 3, 4)) == "01:02:03,004");
    check("T02 100 小时按实际位数", format_srt_time(mk(100, 0, 0, 0)) == "100:00:00,000");

    check("T02 59,999 + 1ms 进分", same_time(Time::from_ms(mk(0, 0, 59, 999).to_ms() + 1), mk(0, 1, 0, 0)));
    check("T02 59:59,500 + 2s 进时", same_time(Time::from_ms(mk(0, 59, 59, 500).to_ms() + 2000), mk(1, 0, 1, 500)));
    check("T02 09:59:59,999 + 2s 进十位", same_time(Time::from_ms(mk(9, 59, 59, 999).to_ms() + 2000), mk(10, 0, 1, 999)));
    check("T02 25:01:01,000 往返一致", Time::from_ms(90061000LL).to_ms() == 90061000LL &&
                                           format_srt_time(Time::from_ms(90061000LL)) == "25:01:01,000");
    check("T02 负毫秒不支持由平移层拦截（to_ms 单测略）", mk(0, 0, 5, 0).to_ms() == 5000);
}

void test_shift_basic() {
    std::cout << "\n== T03 平移基本语义 ==\n";
    ParseResult r = load_pipeline("sample_tags.srt");
    check("T03 sample_tags 解析 6 块 0 警告", r.subs.size() == 6 && r.warnings.empty());

    std::vector<Subt> plus2 = shift_subtitles(r.subs, 2000);
    check("T03 原数组未被修改（首块仍 00:00:01,000）", same_time(r.subs[0].begin, mk(0, 0, 1, 0)));
    check("T03 +2s 首块 00:00:03,000 --> 00:00:27,000",
          same_time(plus2[0].begin, mk(0, 0, 3, 0)) && same_time(plus2[0].end, mk(0, 0, 27, 0)));
    check("T03 +2s 末块 00:00:47,500 --> 00:00:52,000",
          same_time(plus2.back().begin, mk(0, 0, 47, 500)) && same_time(plus2.back().end, mk(0, 0, 52, 0)));

    bool intact = true;
    for (size_t i = 0; i < r.subs.size(); ++i) {
        if (plus2[i].sid != r.subs[i].sid || plus2[i].content != r.subs[i].content ||
            !same_runs(plus2[i].runs, r.subs[i].runs) || plus2[i].raw != r.subs[i].raw) {
            intact = false;
        }
    }
    check("T03 平移只改时间: sid/content/runs/raw 全不变", intact);

    std::vector<Subt> minus1 = shift_subtitles(r.subs, -1000);
    check("T03 -1s 首块恰好落在 00:00:00,000（边界合法）",
          same_time(minus1[0].begin, mk(0, 0, 0, 0)));
    check("T03 -1s 末块 00:00:44,500 --> 00:00:49,000",
          same_time(minus1.back().begin, mk(0, 0, 44, 500)) && same_time(minus1.back().end, mk(0, 0, 49, 0)));

    // 大幅平移跨小时
    std::vector<Subt> big = shift_subtitles(r.subs, (3600 + 125) * 1000LL); // +1h2m5s
    check("T03 +1:02:05 首块 01:02:06,000 --> 01:02:30,000",
          same_time(big[0].begin, mk(1, 2, 6, 0)) && same_time(big[0].end, mk(1, 2, 30, 0)));
}

void test_shift_errors() {
    std::cout << "\n== T04 平移错误与强异常安全 ==\n";
    ParseResult r = load_pipeline("sample_tags.srt");

    bool threw = false;
    try {
        shift_subtitles_inplace(r.subs, -1001);
    } catch (const ShiftError& e) {
        threw = (e.sid == 0);
    }
    check("T04 提前 1.001s 抛 ShiftError(SID 0)", threw);
    check("T04 抛异常后原数组保持不变", same_time(r.subs[0].begin, mk(0, 0,1, 0)) &&
                                             same_time(r.subs[5].end, mk(0, 0, 50, 0)));

    std::vector<Subt> late = shift_subtitles(r.subs, 10LL * 3600 * 1000); // +10h
    bool threw2 = false;
    try {
        shift_subtitles_inplace(late, 9990LL * 3600 * 1000); // 结果 > 9999h
    } catch (const ShiftError& e) {
        threw2 = (e.sid == 0); // 首块最先越界：10:00:01 再 +9990h 超过上限
    }
    check("T04 平移后超过 9999:59:59,999 抛 ShiftError(SID 0)", threw2);

    bool threw3 = false;
    try {
        shift_subtitles(r.subs, SRT_MAX_MS + 1);
    } catch (const ShiftError&) {
        threw3 = true;
    }
    check("T04 步长本身超范围抛 ShiftError", threw3);

    // 手工构造非法字段(分钟 60)应被平移层拦截
    Subt bad;
    bad.sid = 7;
    bad.begin = mk(0, 60, 0, 0);
    bad.end = mk(1, 0, 0, 0);
    bad.content = "x";
    bool threw4 = false;
    try {
        shift_subtitles(std::vector<Subt>{bad}, 1000);
    } catch (const ShiftError& e) {
        threw4 = (e.sid == 7);
    }
    check("T04 原始时间字段越界抛 ShiftError(SID 7)", threw4);

    // 终点超过上限（构造 9999:59:59,500 + 1s）
    Subt near_top;
    near_top.sid = 8;
    near_top.begin = mk(9999, 59, 59, 0);
    near_top.end = mk(9999, 59, 59, 500);
    near_top.content = "x";
    bool threw5 = false;
    try {
        shift_subtitles(std::vector<Subt>{near_top}, 1000);
    } catch (const ShiftError&) {
        threw5 = true;
    }
    check("T04 终点越过上限抛 ShiftError", threw5);
}

void test_srt_roundtrip() {
    std::cout << "\n== T05 SRT 写回 ==\n";
    ParseResult r = load_pipeline("sample_tags.srt");
    std::vector<Subt> plus2 = shift_subtitles(r.subs, 2000);
    std::string srt = build_srt(plus2);

    check("T05 首行是序号 0", srt.rfind("0\n00:00:03,000 --> 00:00:27,000\n", 0) == 0);
    check("T05 保留选做样式标签",
          contains(srt, "<font=3,color=red>red big text</fc> and normal text") &&
          contains(srt, "<color=red>default size red</fc>") &&
          contains(srt, "<font=2>default black small</fc>"));
    check("T05 块间恰好一个空行", contains(srt, "\n\n1\n00:00:28,500 --> 00:00:32,000\n"));
    check("T05 末尾恰好一个换行", !srt.empty() && srt.back() == '\n' &&
                                      (srt.size() < 2 || srt[srt.size() - 2] != '\n'));

    // 直接对写出的文本做词法/语法回读
    std::vector<std::string> lines;
    {
        size_t start = 0;
        while (start < srt.size()) {
            size_t nl = srt.find('\n', start);
            if (nl == std::string::npos) nl = srt.size();
            lines.push_back(srt.substr(start, nl - start));
            start = nl + 1;
        }
    }
    ParseResult again = parse(lex(lines));
    check("T05 写回再解析: 6 块 0 警告", again.subs.size() == 6 && again.warnings.empty());
    bool same = (again.subs.size() == plus2.size());
    if (same) {
        for (size_t i = 0; i < plus2.size(); ++i) {
            if (!same_subt(again.subs[i], plus2[i])) same = false;
        }
    }
    check("T05 写回再解析: 时间/正文/runs/raw 全部一致（数据不丢）", same);

    // 去标签模式
    std::string plain = build_srt(plus2, true);
    check("T05 strip_tags: 无任何 < 标签残片", plain.find('<') == std::string::npos);
    check("T05 strip_tags: 纯文本与 content 对应",
          contains(plain, "red big text and normal text") &&
          contains(plain, "default size red\ndefault black small\nplain default line"));

    // 空数组
    check("T05 空字幕数组导出空串", build_srt(std::vector<Subt>{}).empty());
}

void test_real_file_chain() {
    std::cout << "\n== T06 真实文件整链（1309 块）==\n";
    ParseResult r = load_pipeline("subtitle.srt");
    check("T06 真实文件解析 1309 块 / 90 警告", r.subs.size() == 1309 && r.warnings.size() == 90);

    std::vector<Subt> shifted = shift_subtitles(r.subs, 2000);
    std::string srt = build_srt(shifted);

    std::vector<std::string> lines;
    {
        size_t start = 0;
        while (start < srt.size()) {
            size_t nl = srt.find('\n', start);
            if (nl == std::string::npos) nl = srt.size();
            lines.push_back(srt.substr(start, nl - start));
            start = nl + 1;
        }
    }
    ParseResult again = parse(lex(lines));
    check("T06 写回再解析仍是 1309 块 / 90 警告",
          again.subs.size() == 1309 && again.warnings.size() == 90);

    bool delta_ok = (again.subs.size() == r.subs.size());
    bool body_ok = delta_ok;
    if (delta_ok) {
        for (size_t i = 0; i < r.subs.size(); ++i) {
            if (again.subs[i].begin.to_ms() - r.subs[i].begin.to_ms() != 2000) delta_ok = false;
            if (again.subs[i].end.to_ms() - r.subs[i].end.to_ms() != 2000) delta_ok = false;
            if (again.subs[i].sid != r.subs[i].sid ||
                again.subs[i].content != r.subs[i].content ||
                again.subs[i].raw != r.subs[i].raw ||
                !same_runs(again.subs[i].runs, r.subs[i].runs)) body_ok = false;
        }
    }
    check("T06 每条字幕起止时间都精确 +2000ms", delta_ok);
    check("T06 每条字幕 sid/content/raw/runs 与原文一致", body_ok);
    check("T06 平移后首块时间 00:00:03,000", contains(srt, "0\n00:00:03,000 --> "));
    check("T06 输出保留 <i> / </i> 斜体标签", contains(srt, "<i>") && contains(srt, "</i>"));
}

void test_html() {
    std::cout << "\n== T07 HTML 样式预览 ==\n";
    ParseResult r = load_pipeline("sample_tags.srt");
    std::vector<Subt> plus2 = shift_subtitles(r.subs, 2000);
    std::string html = build_html(plus2, "选做样例 <预览>", 2000, "sample_tags.srt");

    check("T07 完整 HTML 文档头", html.rfind("<!DOCTYPE html>", 0) == 0 &&
                                      contains(html, "<meta charset=\"utf-8\">") &&
                                      contains(html, "</html>"));
    check("T07 标题做 HTML 转义", contains(html, "<title>选做样例 &lt;预览&gt;</title>") &&
                                      contains(html, "<h1>选做样例 &lt;预览&gt;</h1>"));
    check("T07 页眉展示平移量与来源", contains(html, "+2.000 s (+2000 ms)") &&
                                          contains(html, "sample_tags.srt"));
    check("T07 共 6 张字幕卡片", count_occurrences(html, "<li class=\"sub\"") == 6);
    check("T07 译文区偏移后时间正确", contains(html, "00:00:03,000 → 00:00:27,000") &&
                                          contains(html, "00:00:47,500 → 00:00:52,000"));

    // 样式映射: 3号红(font=3,color=red) / 2号黑(font=2) / 默认色红 / 5号黑
    check("T07 3号红: font-size:18px;color:red", contains(html, "font-size:18px;color:red\">red big text</span>"));
    check("T07 2号黑: font-size:14px;color:black", contains(html, "font-size:14px;color:black\">default black small</span>"));
    check("T07 省略字号默认 5 号红: font-size:28px;color:red",
          contains(html, "font-size:28px;color:red\">default size red</span>"));
    check("T07 普通文本默认 5 号黑（含前导换行）",
          contains(html, "font-size:28px;color:black\">\nplain default line</span>"));

    // 跨行标签与正文换行
    check("T07 跨行标签文本正确拼接（sub\\ntitle）",
          contains(html, "font-size:18px;color:red\">sub\ntitle</span>"));
    check("T07 正文换行保留为真实换行 + pre-wrap",
          contains(html, " tag spans lines,\ncontent newlines stay</span>") &&
          contains(html, "white-space:pre-wrap"));

    // 真实文件: 斜体与默认样式
    ParseResult real = load_pipeline("subtitle.srt");
    std::string real_html = build_html(real.subs, "subtitle.srt", 0, "subtitle.srt");
    check("T07 真实文件 1309 张卡片",
          count_occurrences(real_html, "<li class=\"sub\"") == 1309);
    check("T07 真实文件出现斜体 font-style:italic", contains(real_html, "font-style:italic"));
    check("T07 真实文件默认 5 号黑样式存在", contains(real_html, "font-size:28px;color:black"));
    check("T07 未平移页眉显示 未平移", contains(real_html, "未平移"));
    check("T07 真实文件 HTML 体积合理(>200KB)", real_html.size() > 200000);
    std::cout << "  (真实文件 HTML 大小: " << real_html.size() << " 字节)\n";

    // 安全: 自定义/恶意内容必须转义，非法颜色回退黑色
    Subt evil;
    evil.sid = 99;
    evil.begin = mk(0, 0, 1, 0);
    evil.end = mk(0, 0, 2, 0);
    evil.content = "<script>alert(\"x\")&</script>";
    StyleRun run;
    run.text = "<img src=x onerror=alert(1)>&";
    run.font_size = 3;
    run.color = "red;position:fixed";
    run.italic = true;
    evil.runs.push_back(run);
    std::string evil_html = build_html(std::vector<Subt>{evil}, "T<i>", 0, "evil.srt");
    check("T07 恶意正文被转义（无 <script>/<img> 注入）",
          !contains(evil_html, "<script>") && !contains(evil_html, "<img ") &&
          contains(evil_html, "&lt;img src=x onerror=alert(1)&gt;&amp;"));
    check("T07 非法颜色回退 black", contains(evil_html, "color:black;font-style:italic\">"));
    check("T07 斜体与字号同时生效",
          contains(evil_html, "font-size:18px;color:black;font-style:italic\""));
    check("T07 标题注入被转义", contains(evil_html, "<title>T&lt;i&gt;</title>") &&
                                    !contains(evil_html, "<title>T<i>"));

    // 空字幕与空数组
    Subt empty;
    empty.sid = 1;
    empty.begin = mk(0, 0, 0, 0);
    empty.end = mk(0, 0, 1, 0);
    std::string empty_html = build_html(std::vector<Subt>{empty}, "", 0, "");
    check("T07 空字幕显示占位",
          contains(empty_html, "（空字幕）") && contains(empty_html, "class=\"dur\">1.000 s"));
    std::string none_html = build_html(std::vector<Subt>{}, "空", 0, "");
    check("T07 空数组也生成合法页面", contains(none_html, "0 条字幕") &&
                                          contains(none_html, "</html>"));
}

} // namespace

int main() {
    std::cout << "===== 3号 自测: 时间平移 / SRT 写回 / HTML 预览 =====\n";
    try {
        test_parse_shift_seconds();
        test_time_and_format();
        test_shift_basic();
        test_shift_errors();
        test_srt_roundtrip();
        test_real_file_chain();
        test_html();
    } catch (const std::exception& e) {
        std::cout << "[异常] " << e.what() << "\n";
        ++g_fail;
    }

    std::cout << "\n自测结束: 通过 " << g_pass << " 项, 失败 " << g_fail << " 项\n";
    return g_fail == 0 ? 0 : 1;
}
