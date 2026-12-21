// ============================================================
// parser_test.cpp —— 2号 语法分析器 内置自测 + 文件模式
// 编译:
//   g++ -std=c++17 -Wall -Wextra -DLEXER_NO_MAIN lexer.cpp parser.cpp parser_test.cpp -o parsertest
// 运行:
//   ./parsertest                  # 内置自测
//   ./parsertest subtitle.srt     # 解析真实字幕
//   ./parsertest sample_tags.srt  # 解析选做标签样例(打印样式分段)
// ============================================================
#include <cstdio>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

#include "common.h"
#include "parser.h"

static int g_pass = 0;
static int g_fail = 0;

static void check(bool ok, const std::string& name, const std::string& detail = "") {
    if (ok) {
        ++g_pass;
        std::cout << "[PASS] " << name << "\n";
    } else {
        ++g_fail;
        std::cout << "[FAIL] " << name << (detail.empty() ? "" : "  -- " + detail) << "\n";
    }
}

static std::vector<std::string> to_lines(const std::string& src) {
    std::vector<std::string> lines;
    std::string cur;
    for (char c : src) {
        if (c == '\n') { lines.push_back(cur); cur.clear(); }
        else if (c != '\r') cur += c;
    }
    if (!cur.empty()) lines.push_back(cur);
    return lines;
}

static ParseResult parse_text(const std::string& src) {
    return parse(lex(to_lines(src)));
}

static std::string display(const std::string& s) {
    std::string out;
    for (char c : s) {
        if (c == '\n') out += "\\n";
        else if (c == '\t') out += "\\t";
        else out += c;
    }
    return out;
}

static bool same_style(const StyleRun& r, int font, const std::string& color, bool italic) {
    return r.font_size == font && r.color == color && r.italic == italic;
}

static bool runs_join_equals_content(const Subt& s) {
    std::string joined;
    for (const StyleRun& r : s.runs) joined += r.text;
    return joined == s.content;
}

template <typename Fn>
static bool catch_syntax(Fn fn, SyntaxError& out) {
    try {
        fn();
    } catch (const SyntaxError& e) {
        out = e;
        return true;
    } catch (...) {
    }
    return false;
}

// ---------- 内置自测 ----------
static void run_unit_tests() {
    // 1. 基本单块
    {
        auto r = parse_text(
            "0\n"
            "00:00:01,000 --> 00:00:25,000\n"
            "English subtitle by : Eduun\n"
            "\n");
        check(r.subs.size() == 1 && r.warnings.empty(), "T1 基本单块: 1 块 0 警告");
        const Subt& s = r.subs[0];
        check(s.sid == 0 && s.begin.hour == 0 && s.begin.minute == 0 &&
              s.begin.second == 1 && s.begin.msecond == 0 &&
              s.end.second == 25 && s.end.msecond == 0,
              "T1 SID/时间字段正确");
        check(s.content == "English subtitle by : Eduun", "T1 content 正确");
        check(s.raw == s.content, "T1 无标签时 raw == content");
        check(s.runs.size() == 1 && same_style(s.runs[0], 5, "black", false) &&
              s.runs[0].text == s.content,
              "T1 默认样式 runs = 1 段(5号/黑/非斜体)");
    }

    // 2. 多行正文 + 首尾空格/制表符原样保留
    {
        auto r = parse_text(
            "7\n"
            "00:00:01,000 --> 00:00:03,000\n"
            "  leading and trailing  \n"
            "second line\t\n"
            "\n");
        const std::string want = "  leading and trailing  \nsecond line\t";
        check(r.subs.size() == 1 && r.subs[0].content == want,
              "T2 多行正文/空格/制表符原样保留", "got [" + display(r.subs[0].content) + "]");
        check(r.subs[0].runs.size() == 1 && runs_join_equals_content(r.subs[0]), "T2 runs 拼接 == content");
    }

    // 3. 正文是纯数字, 不能被误判成 SID
    {
        auto r = parse_text(
            "0\n"
            "00:00:01,000 --> 00:00:05,000\n"
            "2024\n"
            "\n");
        check(r.subs.size() == 1 && r.subs[0].content == "2024", "T3 纯数字正文 2024");
    }

    // 4. 文件末尾无空行 / 无换行
    {
        auto r = parse_text(
            "0\n"
            "00:00:01,000 --> 00:00:05,000\n"
            "no trailing blank");
        check(r.subs.size() == 1 && r.subs[0].content == "no trailing blank",
              "T4 末尾无空行/无换行");
    }

    // 5. 开头/块间/末尾多余空行容忍
    {
        auto r = parse_text(
            "\n\n"
            "0\n"
            "00:00:01,000 --> 00:00:05,000\n"
            "a\n"
            "\n\n\n"
            "1\n"
            "00:00:06,000 --> 00:00:07,000\n"
            "b\n"
            "\n");
        check(r.subs.size() == 2 && r.subs[0].content == "a" && r.subs[1].content == "b" &&
              r.subs[1].sid == 1, "T5 多余空行容忍");
    }

    // 6. parse_time
    {
        Time t;
        bool ok1 = parse_time("00:00:01,000", t) && t.hour == 0 && t.minute == 0 &&
                   t.second == 1 && t.msecond == 0;
        bool ok2 = parse_time("01:02:03,045", t) && t.hour == 1 && t.minute == 2 &&
                   t.second == 3 && t.msecond == 45;
        bool bad1 = !parse_time("00:00:01:000", t);
        bool bad2 = !parse_time("0:00:01,000", t);
        bool bad3 = !parse_time("aa:00:01,000", t);
        check(ok1 && ok2 && bad1 && bad2 && bad3, "T6 parse_time 形状解析");
    }

    // 7. 时间字段越界 -> warning 不中断
    {
        auto r = parse_text(
            "0\n"
            "00:60:00,000 --> 00:61:00,000\n"
            "x\n"
            "\n");
        bool has_range_warn = false;
        for (const auto& w : r.warnings)
            if (w.msg.find("越界") != std::string::npos) has_range_warn = true;
        check(r.subs.size() == 1 && r.subs[0].content == "x" && r.warnings.size() == 2 &&
              has_range_warn, "T7 时间越界记 warning 且保留记录");
    }

    // 8. 结束早于开始 -> warning 不中断(对应真实 SID 21)
    {
        auto r = parse_text(
            "21\n"
            "00:56:55,400 --> 00:01:21,400\n"
            "x\n"
            "\n");
        bool has_order_warn = !r.warnings.empty() &&
            r.warnings[0].msg.find("不晚于开始时间") != std::string::npos &&
            r.warnings[0].msg.find("SID 21") != std::string::npos;
        check(r.subs.size() == 1 && r.warnings.size() == 1 && has_order_warn &&
              r.warnings[0].line == 2, "T8 时间倒挂记 warning 且保留记录");
    }

    // 9. 选做: font + color 同时给出, 闭合后回默认
    {
        auto r = parse_text(
            "2\n"
            "00:00:30,500 --> 00:00:35,000\n"
            "<font=3, color=red>red big text</fc> and normal text\n"
            "\n");
        const Subt& s = r.subs[0];
        bool ok = r.warnings.empty() && s.content == "red big text and normal text" &&
                  s.runs.size() == 2 &&
                  same_style(s.runs[0], 3, "red", false) && s.runs[0].text == "red big text" &&
                  same_style(s.runs[1], 5, "black", false) && s.runs[1].text == " and normal text";
        check(ok, "T9 <font=3,color=red>...</fc> 分段与默认回退");
        check(s.raw == "<font=3,color=red>red big text</fc> and normal text",
              "T9 raw 保留规范化标签");
    }

    // 10. 选做: 省略 font / 省略 color 的默认值
    {
        auto r = parse_text(
            "3\n"
            "00:00:35,500 --> 00:00:40,000\n"
            "< color=red>default size red</fc>\n"
            "<font=2>default black small</fc>\n"
            "plain default line\n"
            "\n");
        const Subt& s = r.subs[0];
        bool ok = r.warnings.empty() && s.runs.size() == 4 &&
                  same_style(s.runs[0], 5, "red", false) &&
                  s.runs[0].text == "default size red" &&
                  same_style(s.runs[1], 5, "black", false) &&
                  s.runs[1].text == "\n" &&
                  same_style(s.runs[2], 2, "black", false) &&
                  s.runs[2].text == "default black small" &&
                  same_style(s.runs[3], 5, "black", false) &&
                  s.runs[3].text == "\nplain default line" &&
                  s.content == "default size red\ndefault black small\nplain default line";
        check(ok, "T10 省略 font 用 5号 / 省略 color 用黑色 + 换行保留");
    }

    // 11. 选做: 标签跨行(体内换行无效), 正文换行有效
    {
        auto r = parse_text(
            "4\n"
            "00:00:40,500 --> 00:00:45,000\n"
            "<font=3,\n"
            "color=red>sub\n"
            "title</fc> tag spans lines,\n"
            "content newlines stay\n"
            "\n");
        const Subt& s = r.subs[0];
        bool ok = r.warnings.empty() && s.runs.size() == 2 &&
                  same_style(s.runs[0], 3, "red", false) && s.runs[0].text == "sub\ntitle" &&
                  same_style(s.runs[1], 5, "black", false) &&
                  s.runs[1].text == " tag spans lines,\ncontent newlines stay" &&
                  s.content == "sub\ntitle tag spans lines,\ncontent newlines stay";
        check(ok, "T11 标签跨行/正文换行保留");
    }

    // 12. 斜体: <i> ... </ i> / </ I>, 与 font/color 独立共存
    {
        auto r = parse_text(
            "0\n"
            "00:00:01,000 --> 00:00:05,000\n"
            "a<i>b</ I>c\n"
            "\n");
        const Subt& s = r.subs[0];
        bool ok = r.warnings.empty() && s.content == "abc" && s.runs.size() == 3 &&
                  same_style(s.runs[0], 5, "black", false) && s.runs[0].text == "a" &&
                  same_style(s.runs[1], 5, "black", true)  && s.runs[1].text == "b" &&
                  same_style(s.runs[2], 5, "black", false) && s.runs[2].text == "c";
        check(ok, "T12 斜体开闭(含大写 I/带空格)与默认样式共存");
    }

    // 13. 斜体与 font/color 同时生效(独立共存)
    {
        auto r = parse_text(
            "0\n"
            "00:00:01,000 --> 00:00:05,000\n"
            "<font=3,color=red><i>bold red</i></fc>plain\n"
            "\n");
        const Subt& s = r.subs[0];
        bool ok = r.warnings.empty() && s.runs.size() == 2 &&
                  same_style(s.runs[0], 3, "red", true) && s.runs[0].text == "bold red" &&
                  same_style(s.runs[1], 5, "black", false) && s.runs[1].text == "plain";
        check(ok, "T13 斜体 + font/color 独立共存");
    }

    // 14. 真实文件式不配对标签: 孤立 </ i> 忽略 + 未闭合 <i> 自动闭合
    {
        auto r = parse_text(
            "0\n"
            "00:00:01,000 --> 00:00:05,000\n"
            "stray close</ i>\n"
            "\n"
            "1\n"
            "00:00:06,000 --> 00:00:07,000\n"
            "<i>unclosed open\n"
            "\n");
        bool ok = r.subs.size() == 2 && r.subs[0].content == "stray close" &&
                  r.subs[0].runs.size() == 1 && same_style(r.subs[0].runs[0], 5, "black", false) &&
                  r.subs[1].content == "unclosed open" &&
                  r.subs[1].runs.size() == 1 && same_style(r.subs[1].runs[0], 5, "black", true) &&
                  r.warnings.size() == 2;
        check(ok, "T14 孤立斜体闭合忽略 / 未闭合斜体自动闭合(warning)");
    }

    // 15. font/color 嵌套: 内层独立默认值, </fc> 回外层
    {
        auto r = parse_text(
            "0\n"
            "00:00:01,000 --> 00:00:05,000\n"
            "<font=3,color=red>a<font=2>b</fc>c</fc>\n"
            "\n");
        const Subt& s = r.subs[0];
        bool ok = r.warnings.empty() && s.runs.size() == 3 &&
                  same_style(s.runs[0], 3, "red", false)   && s.runs[0].text == "a" &&
                  same_style(s.runs[1], 2, "black", false) && s.runs[1].text == "b" &&
                  same_style(s.runs[2], 3, "red", false)   && s.runs[2].text == "c";
        check(ok, "T15 font/color 嵌套栈: 省略属性用默认, 闭合回外层");
    }

    // 16. 未闭合 font 标签 / 非法 font 值
    {
        auto r = parse_text(
            "0\n"
            "00:00:01,000 --> 00:00:05,000\n"
            "<font=3>unclosed\n"
            "\n");
        bool ok = r.warnings.size() == 1 && r.subs[0].content == "unclosed" &&
                  r.subs[0].runs.size() == 1 && same_style(r.subs[0].runs[0], 3, "black", false);
        check(ok, "T16 未闭合 font 标签自动闭合 + warning");

        auto r2 = parse_text(
            "0\n"
            "00:00:01,000 --> 00:00:05,000\n"
            "<font=abc>x</fc>\n"
            "\n");
        bool ok2 = r2.warnings.size() == 1 && r2.subs[0].content == "x" &&
                   r2.subs[0].runs.size() == 1 && same_style(r2.subs[0].runs[0], 5, "black", false);
        check(ok2, "T16 非法 font 值按默认 5号处理 + warning");
    }

    // 17. 只有未知属性的尖括号文本保留，有效样式中的未知属性仍告警。
    {
        auto r = parse_text(
            "0\n"
            "00:00:01,000 --> 00:00:05,000\n"
            "a<b=c>d<foo=bar,font=3>x</fc>\n"
            "\n");
        bool ok = r.subs.size() == 1 && r.subs[0].content == "a<b=c>dx" &&
                  r.subs[0].runs.size() == 2 &&
                  r.subs[0].runs[0].text == "a<b=c>d" && same_style(r.subs[0].runs[0], 5, "black", false) &&
                  r.subs[0].runs[1].text == "x" && same_style(r.subs[0].runs[1], 3, "black", false) &&
                  r.warnings.size() == 1 && r.warnings[0].msg.find("未知标签属性: foo") != std::string::npos;
        check(ok, "T17 尖括号正文保留，合法样式中的未知属性告警");
    }

    // 18. 结构错误: 缺 ARROW / 坏 ARROW / 缺 END / 缺空行分隔 / 非 SID 开头
    {
        SyntaxError e;
        std::vector<Token> no_arrow = {
            {TokenType::SID, "0", 1},
            {TokenType::TIME, "00:00:01,000", 2},
            {TokenType::TIME, "00:00:05,000", 2},
            {TokenType::END, "", 3},
        };
        bool ok1 = catch_syntax([&] { parse(no_arrow); }, e) && e.line == 2;

        std::vector<Token> bad_arrow = {
            {TokenType::SID, "0", 1},
            {TokenType::TIME, "00:00:01,000", 2},
            {TokenType::ARROW, "->", 2},
            {TokenType::TIME, "00:00:05,000", 2},
            {TokenType::END, "", 3},
        };
        bool ok2 = catch_syntax([&] { parse(bad_arrow); }, e) && e.line == 2;

        std::vector<Token> no_end = {
            {TokenType::SID, "0", 1},
            {TokenType::TIME, "00:00:01,000", 2},
            {TokenType::ARROW, "-->", 2},
            {TokenType::TIME, "00:00:05,000", 2},
            {TokenType::TEXT, "x", 3},
        };
        bool ok3 = catch_syntax([&] { parse(no_end); }, e) && e.line == 3;

        std::vector<Token> no_blank = {
            {TokenType::SID, "0", 1},
            {TokenType::TIME, "00:00:01,000", 2},
            {TokenType::ARROW, "-->", 2},
            {TokenType::TIME, "00:00:05,000", 2},
            {TokenType::TEXT, "a", 3},
            {TokenType::SID, "1", 5},
            {TokenType::TIME, "00:00:06,000", 6},
            {TokenType::ARROW, "-->", 6},
            {TokenType::TIME, "00:00:07,000", 6},
            {TokenType::TEXT, "b", 7},
            {TokenType::END, "", 8},
        };
        bool ok4 = catch_syntax([&] { parse(no_blank); }, e) && e.line == 5;

        auto bad_start = [&] {
            parse(lex(to_lines("00:00:01,000 --> 00:00:05,000\nx\n\n")));
        };
        bool ok5 = catch_syntax(bad_start, e) && e.line == 1;

        check(ok1 && ok2 && ok3 && ok4 && ok5, "T18 结构错误抛出 SyntaxError 且定位行号",
              std::string("ok=") + (ok1 ? "1" : "0") + (ok2 ? "1" : "0") + (ok3 ? "1" : "0") +
                  (ok4 ? "1" : "0") + (ok5 ? "1" : "0"));
    }

    // 19. 真实文件 / 选做样例文件(存在才跑)
    {
        std::ifstream f1("subtitle.srt");
        if (f1) {
            f1.close();
            try {
                auto res = parse(lex(read_file_lines("subtitle.srt")));
                bool invariants = true;
                bool no_tag_in_content = true;
                for (const Subt& s : res.subs) {
                    if (!runs_join_equals_content(s)) invariants = false;
                    if (s.content.find('<') != std::string::npos) no_tag_in_content = false;
                }
                check(res.subs.size() == 1309, "T19 真实文件: 1309 块",
                      "got " + std::to_string(res.subs.size()));
                check(res.subs.front().sid == 0 && res.subs.back().sid == 1308,
                      "T19 真实文件: SID 0..1308");
                check(res.subs[0].content == "English subtitle by : Eduun" &&
                      res.subs[0].begin.to_ms() == 1000 && res.subs[0].end.to_ms() == 25000,
                      "T19 真实文件: 第0块 SID/时间/正文正确");
                check(invariants && no_tag_in_content, "T19 真实文件: 分段不变式 + content 无标签");

                int w_time = 0, w_stray_i = 0, w_unclosed_i = 0, w_other = 0;
                for (const auto& w : res.warnings) {
                    if (w.msg.find("不晚于开始时间") != std::string::npos) ++w_time;
                    else if (w.msg.find("多余的斜体闭合标签") != std::string::npos) ++w_stray_i;
                    else if (w.msg.find("斜体标签 <i> 未闭合") != std::string::npos) ++w_unclosed_i;
                    else ++w_other;
                }
                check(w_time == 1 && w_stray_i == 82 && w_unclosed_i == 7 && w_other == 0 &&
                      res.warnings.size() == 90,
                      "T19 真实文件: 90 条警告(时间倒挂1 + 孤立闭斜体82 + 未闭合斜体7)",
                      "time=" + std::to_string(w_time) + " stray=" + std::to_string(w_stray_i) +
                          " unclosed=" + std::to_string(w_unclosed_i) + " other=" + std::to_string(w_other));
                bool sid21_warn = false;
                for (const auto& w : res.warnings)
                    if (w.msg.find("SID 21") != std::string::npos &&
                        w.msg.find("不晚于开始时间") != std::string::npos) sid21_warn = true;
                check(sid21_warn, "T19 真实文件: SID 21 时间倒挂有 warning");
            } catch (const std::exception& e) {
                check(false, "T19 真实文件解析", e.what());
            }
        } else {
            std::cout << "[SKIP] T19 未找到 subtitle.srt\n";
        }
    }
    {
        std::ifstream f2("sample_tags.srt");
        if (f2) {
            f2.close();
            try {
                auto res = parse(lex(read_file_lines("sample_tags.srt")));
                bool ok = res.subs.size() == 6 && res.warnings.empty();
                check(ok, "T20 sample_tags.srt: 6 块 0 警告",
                      "subs=" + std::to_string(res.subs.size()) +
                          " warnings=" + std::to_string(res.warnings.size()));
                if (res.subs.size() == 6) {
                    const Subt& s2 = res.subs[2];
                    bool ok2 = s2.runs.size() == 2 &&
                        same_style(s2.runs[0], 3, "red", false) &&
                        s2.runs[0].text == "red big text" &&
                        same_style(s2.runs[1], 5, "black", false) &&
                        s2.runs[1].text == " and normal text";
                    const Subt& s3 = res.subs[3];
                    bool ok3 = s3.runs.size() == 4 &&
                        same_style(s3.runs[0], 5, "red", false) &&
                        s3.runs[0].text == "default size red" &&
                        same_style(s3.runs[1], 5, "black", false) &&
                        s3.runs[1].text == "\n" &&
                        same_style(s3.runs[2], 2, "black", false) &&
                        s3.runs[2].text == "default black small" &&
                        same_style(s3.runs[3], 5, "black", false) &&
                        s3.runs[3].text == "\nplain default line";
                    const Subt& s4 = res.subs[4];
                    bool ok4 = s4.runs.size() == 2 &&
                        same_style(s4.runs[0], 3, "red", false) &&
                        s4.runs[0].text == "sub\ntitle" &&
                        same_style(s4.runs[1], 5, "black", false) &&
                        s4.runs[1].text == " tag spans lines,\ncontent newlines stay";
                    check(ok2 && ok3 && ok4, "T20 sample_tags.srt: 标签/省略默认值/跨行标签分段正确");
                    bool inv = true;
                    for (const Subt& s : res.subs) if (!runs_join_equals_content(s)) inv = false;
                    check(inv, "T20 sample_tags.srt: 全部分段拼接 == content");
                }
            } catch (const std::exception& e) {
                check(false, "T20 sample_tags.srt 解析", e.what());
            }
        } else {
            std::cout << "[SKIP] T20 未找到 sample_tags.srt\n";
        }
    }
}

static std::string fmt_time(const Time& t) {
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%02d:%02d:%02d,%03d",
                  t.hour, t.minute, t.second, t.msecond);
    return std::string(buf);
}

// ---------- 文件模式 ----------
static void print_subt(const Subt& s, size_t index) {
    std::cout << "[" << index << "] SID " << s.sid << "  "
              << fmt_time(s.begin) << " --> " << fmt_time(s.end) << "\n";
    std::cout << "    content: \"" << display(s.content) << "\"\n";
    std::cout << "    runs(" << s.runs.size() << "):\n";
    for (const StyleRun& r : s.runs) {
        std::cout << "      (" << r.font_size << "号, " << r.color << ", "
                  << (r.italic ? "斜体" : "非斜体") << ") \"" << display(r.text) << "\"\n";
    }
    if (s.raw != s.content) std::cout << "    raw: \"" << display(s.raw) << "\"\n";
}

static int run_file_mode(const std::string& path) {
    try {
        auto tokens = lex(read_file_lines(path));
        auto res = parse(tokens);
        std::cout << "文件 " << path << ": 解析成功, 共 " << res.subs.size()
                  << " 块, " << res.warnings.size() << " 条警告\n";

        size_t bad_runs = 0;
        for (const Subt& s : res.subs)
            if (!runs_join_equals_content(s)) ++bad_runs;
        std::cout << "分段不变式(∑runs.text == content): "
                  << (bad_runs == 0 ? "全部通过" : "失败 " + std::to_string(bad_runs) + " 块") << "\n";

        if (res.subs.size() <= 20) {
            for (size_t i = 0; i < res.subs.size(); ++i) print_subt(res.subs[i], i);
        } else {
            print_subt(res.subs.front(), 0);
            std::cout << "...\n";
            print_subt(res.subs.back(), res.subs.size() - 1);
        }

        if (!res.warnings.empty()) {
            int w_time = 0, w_stray_i = 0, w_unclosed_i = 0, w_other = 0;
            for (const auto& w : res.warnings) {
                if (w.msg.find("不晚于开始时间") != std::string::npos) ++w_time;
                else if (w.msg.find("多余的斜体闭合标签") != std::string::npos) ++w_stray_i;
                else if (w.msg.find("斜体标签 <i> 未闭合") != std::string::npos) ++w_unclosed_i;
                else ++w_other;
            }
            std::cout << "警告分类: 时间倒挂=" << w_time << " 孤立闭斜体=" << w_stray_i
                      << " 未闭合斜体=" << w_unclosed_i << " 其他=" << w_other << "\n";
            std::cout << "前 3 条警告:\n";
            for (size_t i = 0; i < res.warnings.size() && i < 3; ++i) {
                std::cout << "  L" << res.warnings[i].line << " " << res.warnings[i].msg << "\n";
            }
        }
        return bad_runs == 0 ? 0 : 1;
    } catch (const LexError& e) {
        std::cout << "词法错误: L" << e.line << " " << e.msg << "\n";
        return 1;
    } catch (const SyntaxError& e) {
        std::cout << "语法错误: L" << e.line << " " << e.msg << "\n";
        return 1;
    } catch (const std::exception& e) {
        std::cout << "错误: " << e.what() << "\n";
        return 1;
    }
}

int main(int argc, char* argv[]) {
    if (argc > 1) return run_file_mode(argv[1]);

    run_unit_tests();
    std::cout << "\n自测结束: 通过 " << g_pass << " 项, 失败 " << g_fail << " 项\n";
    return g_fail == 0 ? 0 : 1;
}
