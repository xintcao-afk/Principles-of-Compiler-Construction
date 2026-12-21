// ============================================================
// SRT 字幕词法分析器 —— 1号成员
// 编译: g++ -std=c++17 -Wall lexer.cpp -o lextest
// 运行: ./lextest               (内置自测用例)
//       ./lextest subtitle.srt  (分析真实字幕文件)
//
// 设计要点（报告里可直接引用）:
//   1. 结构行(序号/时间行)逐行分类识别, 序号行靠"下一行是时间行"前瞻确认;
//   2. 内容区逐字符扫描: 正文原样保留空格换行;
//      标签体(<font=.., color=..> 与 </fc>)内的空格换行全部丢弃, 标签可跨行;
//   3. 词法层只认"形状", 不做语义校验(时间范围 00-59 等归语义层);
//   4. 普通 '<' 保留在正文中；字号/颜色标签缺少 '>' 时报告词法错误。
// ============================================================

#include <cctype>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

#include "common.h"   // Token 定义 / LexError / Time·Subt 结构 —— 全组唯一契约

// ---------- 工具函数 ----------
static bool is_blank_line(const std::string& s) {
    for (char c : s)
        if (!isspace(static_cast<unsigned char>(c))) return false;
    return true;
}

// 时间戳形状: 两位数字':'两位数字':'两位数字','三位数字
// 只查形状不查范围(00-59 的校验归语义层)
static bool match_time(const std::string& s, size_t pos) {
    if (pos + 12 > s.size()) return false;
    for (int k = 0; k < 12; ++k) {
        char c = s[pos + k];
        if (k == 2 || k == 5) { if (c != ':') return false; }
        else if (k == 8)      { if (c != ',') return false; }
        else if (!isdigit(static_cast<unsigned char>(c))) return false;
    }
    return true;
}

// 时间行: <time> 空格* "-->" 空格* <time>
static bool is_time_line(const std::string& s) {
    if (!match_time(s, 0)) return false;
    size_t i = 12;
    while (i < s.size() && isspace(static_cast<unsigned char>(s[i]))) ++i;
    if (i + 3 > s.size() || s.compare(i, 3, "-->") != 0) return false;
    i += 3;
    while (i < s.size() && isspace(static_cast<unsigned char>(s[i]))) ++i;
    return match_time(s, i);
}

// 保留带有已知样式的混合属性标签，未知属性交给语义层报告。
// 只有未知属性的尖括号内容按普通正文处理。
static bool is_style_tag(const std::string& lower, bool starts_inline) {
    if (lower == "i" || lower == "/i" || lower == "/fc" ||
        lower.compare(0, 5, "font=") == 0 || lower.compare(0, 6, "color=") == 0) {
        return true;
    }
    const size_t equal = lower.find('=');
    if (!starts_inline || equal == std::string::npos || equal == 0 ||
        !(isalpha(static_cast<unsigned char>(lower[0])) || lower[0] == '_') ||
        lower.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_-") != equal) {
        return false;
    }
    return lower.find(",font=", equal + 1) != std::string::npos ||
           lower.find(",color=", equal + 1) != std::string::npos;
}

// 试读标签，只在匹配成功时移动正文扫描位置。空行和下一个 '<' 结束试读。
static bool read_tag(const std::vector<std::string>& lines, size_t& line,
                     size_t& column, std::string& body) {
    std::string lower;
    const size_t first = column + 1;
    const bool starts_inline = first < lines[line].size() &&
        !isspace(static_cast<unsigned char>(lines[line][first]));
    for (size_t row = line, pos = first; row < lines.size(); ++row, pos = 0) {
        if (row != line && is_blank_line(lines[row])) break;
        for (; pos < lines[row].size(); ++pos) {
            const char c = lines[row][pos];
            if (c == '<') return false;
            if (c == '>') {
                if (!is_style_tag(lower, starts_inline)) return false;
                line = row;
                column = pos + 1;
                return true;
            }
            if (!isspace(static_cast<unsigned char>(c))) {
                body += c;
                lower += static_cast<char>(tolower(static_cast<unsigned char>(c)));
            }
        }
    }
    if (lower.compare(0, 5, "font=") == 0 || lower.compare(0, 6, "color=") == 0)
        throw LexError{static_cast<int>(line) + 1, "标签 '<' 未闭合(缺 '>')"};
    return false;
}

// ---------- 词法分析主函数 ----------
// 输入: 按行切好的源文件(调用方已去掉行尾 '\r')
// 输出: Token 流, 末尾附一个 END
std::vector<Token> lex(const std::vector<std::string>& lines) {
    std::vector<Token> out;
    const size_t n = lines.size();
    size_t i = 0;

    auto emit = [&](TokenType t, const std::string& text, int line) {
        out.push_back({t, text, line});
    };

    while (i < n) {
        const std::string& cur = lines[i];
        int ln = static_cast<int>(i) + 1;     // 行号从 1 起

        if (is_blank_line(cur)) {             // 空行: 字幕块分隔符
            emit(TokenType::BLANK, "", ln);
            ++i;
            continue;
        }

        if (is_time_line(cur)) {              // 时间行 → TIME ARROW TIME
            emit(TokenType::TIME, cur.substr(0, 12), ln);
            emit(TokenType::ARROW, "-->", ln);
            size_t p = cur.find("-->") + 3;
            while (p < cur.size() && isspace(static_cast<unsigned char>(cur[p]))) ++p;
            emit(TokenType::TIME, cur.substr(p, 12), ln);
            ++i;
            // 时间行之后直接扫描正文，首行即使像时间行也按正文处理。
            if (i == n || is_blank_line(lines[i])) continue;
        } else {
            // 序号去掉首尾空白后为纯数字，且下一行必须为时间行。
            size_t sb = 0, se = cur.size();
            while (sb < se && isspace(static_cast<unsigned char>(cur[sb]))) ++sb;
            while (se > sb && isspace(static_cast<unsigned char>(cur[se - 1]))) --se;
            std::string sid = cur.substr(sb, se - sb);
            bool all_digits = !sid.empty();
            for (char c : sid)
                if (!isdigit(static_cast<unsigned char>(c))) { all_digits = false; break; }
            if (all_digits && i + 1 < n && is_time_line(lines[i + 1])) {
                emit(TokenType::SID, sid, ln);
                ++i;
                continue;
            }
        }

        // ---------- 内容区: 逐字符扫描, 直到空行/文件尾 ----------
        std::string buf;
        bool in_content = true;
        while (in_content && i < n) {
            std::string s = lines[i];         // 按值拷贝, 标签跨行会改变 i
            int ln2 = static_cast<int>(i) + 1;
            size_t j = 0;
            bool line_done = false;
            while (!line_done) {
                if (j >= s.size()) { line_done = true; break; }
                char c = s[j];
                std::string body;
                if (c != '<' || !read_tag(lines, i, j, body)) {
                    buf += c;
                    ++j;
                    continue;
                }
                // 确认为标签：先交出已累积的正文，再发送去空白后的标签体。
                if (!buf.empty()) {
                    emit(TokenType::TEXT, buf, ln2);
                    buf.clear();
                }
                emit(body[0] == '/' ? TokenType::TAG_CLOSE : TokenType::TAG_OPEN, body, ln2);
                s = lines[i];
                ln2 = static_cast<int>(i) + 1;
            }
            // 本行扫完, 决定内容区是否继续
            if (i + 1 >= n) {                 // 文件尾: 收尾退出
                if (!buf.empty()) { emit(TokenType::TEXT, buf, ln2); buf.clear(); }
                ++i;
                in_content = false;
            } else if (is_blank_line(lines[i + 1])) {  // 下一行是空行: 内容区结束
                if (!buf.empty()) { emit(TokenType::TEXT, buf, ln2); buf.clear(); }
                ++i;                          // i 指向空行, 由主循环发 BLANK
                in_content = false;
            } else {
                buf += '\n';                  // 正文换行: 原样保留在 TEXT 里
                ++i;
            }
        }
    }
    emit(TokenType::END, "", static_cast<int>(n));
    return out;
}

// ---------- 文件读取入口（对接 4 号：词法器只收"行数组"） ----------
// 处理: 去 \r(Windows 换行)、去 UTF-8 BOM; 末尾无换行的最后一行也能收
std::vector<std::string> read_file_lines(const std::string& path) {
    std::ifstream in(path);
    if (!in) throw std::runtime_error("无法打开文件: " + path);
    std::vector<std::string> lines;
    std::string cur;
    bool first = true;
    while (std::getline(in, cur)) {
        if (!cur.empty() && cur.back() == '\r') cur.pop_back();
        if (first && cur.size() >= 3 &&
            (unsigned char)cur[0] == 0xEF && (unsigned char)cur[1] == 0xBB &&
            (unsigned char)cur[2] == 0xBF) {
            cur = cur.substr(3);              // 去 UTF-8 BOM
        }
        first = false;
        lines.push_back(cur);
    }
    return lines;
}

// ---------- 自测与入口(仅单独编译词法器时生效) ----------
// 2号/4号集成链接本文件时加 -DLEXER_NO_MAIN, 避免多重定义 main:
//   g++ -std=c++17 -Wall -DLEXER_NO_MAIN lexer.cpp parser.cpp parser_test.cpp -o parsertest
#ifndef LEXER_NO_MAIN
static void print_tokens(const std::string& title, const std::vector<Token>& ts) {
    std::cout << "----- " << title << " -----\n";
    for (const auto& t : ts)
        std::cout << token_name(t.type) << " (L" << t.line << ")\t[" << t.text << "]\n";
    std::cout << "\n";
}

static std::vector<std::string> to_lines(const std::string& src) {
    std::vector<std::string> lines;
    std::string cur;
    for (char c : src) {
        if (c == '\n') { lines.push_back(cur); cur.clear(); }
        else if (c != '\r') cur += c;
    }
    if (!cur.empty()) lines.push_back(cur);   // 末尾无换行也能收
    return lines;
}

int main(int argc, char* argv[]) {
    // 文件模式: ./lextest subtitle.srt —— 读真实字幕文件, 输出 Token 流 + 统计
    if (argc > 1) {
        try {
            std::vector<std::string> lines = read_file_lines(argv[1]);
            std::vector<Token> ts = lex(lines);
            print_tokens(std::string("文件 ") + argv[1] + " 的 Token 流", ts);
            std::vector<int> cnt(8, 0);
            for (const auto& t : ts) cnt[static_cast<int>(t.type)]++;
            std::cout << "Token 统计: ";
            for (int k = 0; k < 8; ++k)
                if (cnt[k])
                    std::cout << token_name(static_cast<TokenType>(k)) << "="
                              << cnt[k] << " ";
            std::cout << "\n共 " << lines.size() << " 行, 词法分析成功\n";
        } catch (const LexError& e) {
            std::cout << "词法错误: L" << e.line << " " << e.msg << "\n";
            return 1;
        } catch (const std::exception& e) {
            std::cout << "错误: " << e.what() << "\n";
            return 1;
        }
        return 0;
    }

    // 无参数: 跑内置自测用例
    // 用例1: 正常三块, 含文档示例(内容带冒号)
    print_tokens("用例1 正常字幕",
        lex(to_lines(
            "0\n"
            "00:00:01,000 --> 00:00:25,000\n"
            "English subtitle by : Eduun\n"
            "\n"
            "1\n"
            "00:00:26,500 --> 00:00:30,000\n"
            "Second line\n"
            "\n"
            "2\n"
            "00:00:31,000 --> 00:00:40,000\n"
            "Third\n")));

    // 用例2: 标签跨行(体内换行无效) + 正文换行保留 + 标签后还有正文
    print_tokens("用例2 标签与多行正文",
        lex(to_lines(
            "0\n"
            "00:00:01,000 --> 00:00:25,000\n"
            "<font=3,\n"
            "color=red>sub\n"
            "title</fc> plain\n"
            "\n")));

    // 用例3: 内容行是纯数字(不能被误判成 SID)
    print_tokens("用例3 纯数字内容",
        lex(to_lines(
            "0\n"
            "00:00:01,000 --> 00:00:05,000\n"
            "2024\n"
            "\n")));

    // 用例3b: 序号行带尾随空格(真实 subtitle.srt 第1行就是 "0 ")
    // 回归用例: 断言首 Token 是 SID 且文本为去空白后的 "0"
    {
        auto ts = lex(to_lines(
            "0 \n"
            "00:00:01,000 --> 00:00:25,000\n"
            "hello\n"
            "\n"));
        bool ok = (ts[0].type == TokenType::SID && ts[0].text == "0");
        std::cout << "用例3b 序号行尾随空格: " << (ok ? "通过 ✓ (SID [0])" : "失败 ✘")
                  << "\n\n";
        if (!ok) print_tokens("用例3b 实际输出", ts);
    }

    // 用例4: 文件末尾没有空行
    print_tokens("用例4 末尾无空行",
        lex(to_lines(
            "0\n"
            "00:00:01,000 --> 00:00:05,000\n"
            "no trailing blank\n")));

    // 用例5: 时间行形状的正文、普通 '<' 和尖括号文本都原样保留。
    {
        auto ts = lex(to_lines(
            "0\n"
            "00:00:01,000 --> 00:00:05,000\n"
            "00:00:09,000 --> 00:00:10,000\n"
            "a < b and c\n"
            "a<b=c>d\n"
            "1 < 2 > 0 <i>hello</i> end <\n"));
        bool ok = ts.size() == 10 &&
            ts[4].type == TokenType::TEXT &&
            ts[4].text == "00:00:09,000 --> 00:00:10,000\na < b and c\na<b=c>d\n1 < 2 > 0 " &&
            ts[5].type == TokenType::TAG_OPEN && ts[5].text == "i" &&
            ts[6].type == TokenType::TEXT && ts[6].text == "hello" &&
            ts[7].type == TokenType::TAG_CLOSE && ts[7].text == "/i" &&
            ts[8].type == TokenType::TEXT && ts[8].text == " end <";
        std::cout << "用例5 正文小于号: " << (ok ? "通过" : "失败") << "\n";
        if (!ok) {
            print_tokens("用例5 实际输出", ts);
            return 1;
        }
    }

    std::cout << "自测结束\n";
    return 0;
}
#endif // LEXER_NO_MAIN
