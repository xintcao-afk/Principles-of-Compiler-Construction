// ============================================================
// parser.cpp —— 2号 语法分析器 + 语义动作（含 parse_time / 样式标签解析）
// 编译(与1号词法器联测):
//   g++ -std=c++17 -Wall -Wextra -DLEXER_NO_MAIN lexer.cpp parser.cpp parser_test.cpp -o parsertest
// ============================================================
#include "parser.h"

#include <cctype>
#include <cstdio>
#include <string>
#include <utility>
#include <vector>

namespace {

// ---------- 小工具 ----------
std::string to_lower(std::string s) {
    for (char& c : s)
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

std::string trim(const std::string& s) {
    size_t b = 0, e = s.size();
    while (b < e && std::isspace(static_cast<unsigned char>(s[b]))) ++b;
    while (e > b && std::isspace(static_cast<unsigned char>(s[e - 1]))) --e;
    return s.substr(b, e - b);
}

std::string format_time(const Time& t) {
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%02d:%02d:%02d,%03d",
                  t.hour, t.minute, t.second, t.msecond);
    return std::string(buf);
}

bool all_digits(const std::string& s) {
    if (s.empty()) return false;
    for (char c : s)
        if (!std::isdigit(static_cast<unsigned char>(c))) return false;
    return true;
}

// 颜色值: 颜色名(字母/数字/-/_) 或 #rgb / #rrggbb; 空串非法
bool valid_color(const std::string& v) {
    if (v.empty()) return false;
    if (v[0] == '#') {
        if (v.size() != 4 && v.size() != 7) return false;
        for (size_t i = 1; i < v.size(); ++i)
            if (!std::isxdigit(static_cast<unsigned char>(v[i]))) return false;
        return true;
    }
    for (char c : v) {
        unsigned char u = static_cast<unsigned char>(c);
        if (!(std::isalpha(u) || std::isdigit(u) || c == '-' || c == '_'))
            return false;
    }
    return true;
}

// 追加样式分段: 跳过空串, 相同样式相邻合并
void append_run(std::vector<StyleRun>& runs, const std::string& text,
                int font_size, const std::string& color, bool italic) {
    if (text.empty()) return;
    if (!runs.empty() && runs.back().font_size == font_size &&
        runs.back().color == color && runs.back().italic == italic) {
        runs.back().text += text;
    } else {
        StyleRun r;
        r.text = text;
        r.font_size = font_size;
        r.color = color;
        r.italic = italic;
        runs.push_back(std::move(r));
    }
}

// ---------- 单块字幕的样式/文本累积器 ----------
struct BlockBuilder {
    int font_size = 5;             // 默认 5 号
    std::string color = "black";   // 默认黑色
    bool italic = false;           // 默认非斜体
    int italic_line = 0;           // <i> 起始行, 未闭合告警用

    struct Frame {                 // font/color 标签嵌套栈帧
        int font_size;
        std::string color;
        int line;                  // 开标签行号, 未闭合告警用
    };
    std::vector<Frame> stack;

    std::string pending;           // 尚未落入 runs 的当前样式文本
    std::string content;           // 去标签纯文本
    std::string raw;               // 规范化原始文本(含标签)
    std::vector<StyleRun> runs;

    void flush_pending() {
        append_run(runs, pending, font_size, color, italic);
        pending.clear();
    }

    void on_text(const Token& tok) {
        pending += tok.text;
        content += tok.text;
        raw += tok.text;
    }

    void on_tag_open(const Token& tok, std::vector<ParseWarning>& warns) {
        flush_pending();
        raw += "<" + tok.text + ">";

        std::string body = to_lower(tok.text);
        if (body == "i") {                     // <i> / <I>: 打开斜体
            if (!italic) {
                italic = true;
                italic_line = tok.line;
            }
            return;
        }
        if (body.find('=') == std::string::npos) {  // 既不是 i 也没有属性
            warns.push_back({tok.line, "无法识别的开始标签 <" + tok.text + ">，已忽略"});
            return;
        }

        // 解析 font=.. / color=.. 属性; 省略或非法时按题目默认值(5号/黑色)
        bool recognized = false;
        int  new_font  = 5;
        std::string new_color = "black";

        size_t start = 0;
        while (start <= body.size()) {
            size_t comma = body.find(',', start);
            std::string item = trim(body.substr(
                start, comma == std::string::npos ? std::string::npos : comma - start));
            if (!item.empty()) {
                size_t eq = item.find('=');
                if (eq == std::string::npos) {
                    warns.push_back({tok.line, "标签属性缺少 '=': " + item + "，已忽略"});
                } else {
                    std::string key = trim(item.substr(0, eq));
                    std::string val = trim(item.substr(eq + 1));
                    if (key == "font") {
                        recognized = true;
                        if (!all_digits(val) || val.size() > 9) {
                            warns.push_back({tok.line, "font 属性值非法: \"" + val +
                                                       "\"，按默认 5 号处理"});
                        } else {
                            long long v = 0;
                            for (char c : val) v = v * 10 + (c - '0');
                            if (v < 1) {
                                warns.push_back({tok.line, "font 属性值非法: \"" + val +
                                                           "\"，按默认 5 号处理"});
                            } else {
                                new_font = static_cast<int>(v);
                            }
                        }
                    } else if (key == "color") {
                        recognized = true;
                        if (!valid_color(val)) {
                            warns.push_back({tok.line, "color 属性值非法: \"" + val +
                                                       "\"，按默认黑色处理"});
                        } else {
                            new_color = val;
                        }
                    } else {
                        warns.push_back({tok.line, "未知标签属性: " + key + "，已忽略"});
                    }
                }
            }
            if (comma == std::string::npos) break;
            start = comma + 1;
        }

        if (!recognized) {
            warns.push_back({tok.line, "无法识别的开始标签 <" + tok.text + ">，已忽略"});
            return;
        }
        // 每个样式标签独立给出完整样式: 省略的 font/color 用默认 5号/黑色; 用栈恢复外层
        stack.push_back({font_size, color, tok.line});
        font_size = new_font;
        color = new_color;
    }

    void on_tag_close(const Token& tok, std::vector<ParseWarning>& warns) {
        flush_pending();
        raw += "<" + tok.text + ">";

        std::string body = to_lower(tok.text);
        std::string name = body.size() > 1 ? body.substr(1) : std::string();
        if (name == "fc") {                    // </fc>: 关闭最近的 font/color 样式
            if (stack.empty()) {
                warns.push_back({tok.line, "多余的闭合标签 </fc>，已忽略"});
            } else {
                font_size = stack.back().font_size;
                color = stack.back().color;
                stack.pop_back();
            }
        } else if (name == "i") {              // </i> / </I>: 关闭斜体
            if (!italic) {
                warns.push_back({tok.line, "多余的斜体闭合标签 </i>，已忽略"});
            } else {
                italic = false;
                italic_line = 0;
            }
        } else {
            warns.push_back({tok.line, "无法识别的闭合标签 <" + tok.text + ">，已忽略"});
        }
    }

    void finish(std::vector<ParseWarning>& warns) {
        flush_pending();
        for (const Frame& f : stack) {
            warns.push_back({f.line, "字体/颜色标签未闭合（缺少 </fc>），已自动闭合到字幕块末尾"});
        }
        stack.clear();
        if (italic) {
            warns.push_back({italic_line, "斜体标签 <i> 未闭合（缺少 </i>），已自动闭合到字幕块末尾"});
            italic = false;
        }
    }
};

} // namespace

// ---------- TIME 文本 -> Time ----------
bool parse_time(const std::string& text, Time& out) {
    // 形状: dd:dd:dd,ddd (共 12 字符)
    if (text.size() != 12) return false;
    if (text[2] != ':' || text[5] != ':' || text[8] != ',') return false;
    static const int digit_pos[] = {0, 1, 3, 4, 6, 7, 9, 10, 11};
    for (int pos : digit_pos) {
        if (!std::isdigit(static_cast<unsigned char>(text[static_cast<size_t>(pos)])))
            return false;
    }
    Time t;
    t.hour    = (text[0] - '0') * 10 + (text[1] - '0');
    t.minute  = (text[3] - '0') * 10 + (text[4] - '0');
    t.second  = (text[6] - '0') * 10 + (text[7] - '0');
    t.msecond = (text[9] - '0') * 100 + (text[10] - '0') * 10 + (text[11] - '0');
    out = t;
    return true;
}

// ---------- 语法分析 + 语义动作 ----------
ParseResult parse(const std::vector<Token>& tokens) {
    ParseResult result;
    if (tokens.empty()) throw SyntaxError{1, "Token 流为空"};

    size_t p = 0;
    auto line_of_prev = [&]() -> int { return p > 0 ? tokens[p - 1].line : 1; };

    auto expect = [&](TokenType want, const char* what) -> Token {
        if (p >= tokens.size()) {
            throw SyntaxError{line_of_prev(), std::string("Token 流提前结束，缺少 ") + what};
        }
        Token t = tokens[p];
        if (t.type != want) {
            throw SyntaxError{t.line, std::string("期望 ") + what + "（" + token_name(want) +
                                         "），实际是 " + token_name(t.type) + " [" + t.text + "]"};
        }
        ++p;
        return t;
    };

    auto skip_blanks = [&]() {
        while (p < tokens.size() && tokens[p].type == TokenType::BLANK) ++p;
    };

    auto parse_sid = [&](const Token& tok) -> int {
        if (!all_digits(tok.text)) {
            throw SyntaxError{tok.line, "SID 不是纯数字: [" + tok.text + "]"};
        }
        long long v = 0;
        for (char c : tok.text) {
            v = v * 10 + (c - '0');
            if (v > 2147483647LL) {
                throw SyntaxError{tok.line, "SID 超出 int 范围: " + tok.text};
            }
        }
        return static_cast<int>(v);
    };

    skip_blanks();  // 容忍文件开头/块间多余空行
    while (p < tokens.size() && tokens[p].type != TokenType::END) {
        if (tokens[p].type != TokenType::SID) {
            throw SyntaxError{tokens[p].line,
                              std::string("期望字幕块开头 SID，实际是 ") +
                                  token_name(tokens[p].type) + " [" + tokens[p].text + "]"};
        }

        // ---- 块头: SID TIME ARROW TIME ----
        Token sid_tok = expect(TokenType::SID, "SID");
        Subt sub;
        sub.sid = parse_sid(sid_tok);

        Token begin_tok = expect(TokenType::TIME, "起始 TIME");
        Time begin;
        if (!parse_time(begin_tok.text, begin)) {
            throw SyntaxError{begin_tok.line, "起始时间格式非法: " + begin_tok.text};
        }
        Token arrow_tok = expect(TokenType::ARROW, "ARROW");
        if (arrow_tok.text != "-->") {
            throw SyntaxError{arrow_tok.line, "ARROW 内容应为 \"-->\", 实际是 [" + arrow_tok.text + "]"};
        }
        Token end_tok = expect(TokenType::TIME, "结束 TIME");
        Time end;
        if (!parse_time(end_tok.text, end)) {
            throw SyntaxError{end_tok.line, "结束时间格式非法: " + end_tok.text};
        }
        sub.begin = begin;
        sub.end = end;

        // ---- 时间语义校验(只记 warning, 不中断) ----
        const std::string sid_text = sid_tok.text;
        if (!begin.valid()) {
            result.warnings.push_back({begin_tok.line, "SID " + sid_text +
                ": 起始时间字段越界 " + format_time(begin)});
        }
        if (!end.valid()) {
            result.warnings.push_back({end_tok.line, "SID " + sid_text +
                ": 结束时间字段越界 " + format_time(end)});
        }
        if (begin.to_ms() >= end.to_ms()) {
            result.warnings.push_back({end_tok.line, "SID " + sid_text +
                ": 结束时间 " + format_time(end) + " 不晚于开始时间 " + format_time(begin)});
        }

        // ---- 正文区: TEXT | TAG_OPEN | TAG_CLOSE 的任意序列 ----
        BlockBuilder builder;
        while (p < tokens.size()) {
            const Token& t = tokens[p];
            if (t.type == TokenType::TEXT) {
                builder.on_text(t);
                ++p;
            } else if (t.type == TokenType::TAG_OPEN) {
                builder.on_tag_open(t, result.warnings);
                ++p;
            } else if (t.type == TokenType::TAG_CLOSE) {
                builder.on_tag_close(t, result.warnings);
                ++p;
            } else {
                break;
            }
        }
        builder.finish(result.warnings);
        sub.content = std::move(builder.content);
        sub.runs = std::move(builder.runs);
        sub.raw = std::move(builder.raw);
        result.subs.push_back(std::move(sub));

        // ---- 块结束: BLANK+ 或 END ----
        if (p < tokens.size() && tokens[p].type == TokenType::BLANK) {
            skip_blanks();
        } else if (p < tokens.size() && tokens[p].type == TokenType::END) {
            break;
        } else if (p >= tokens.size()) {
            throw SyntaxError{line_of_prev(), "Token 流提前结束，缺少 END"};
        } else {
            throw SyntaxError{tokens[p].line,
                              std::string("字幕块之后期望空行或 END，实际是 ") +
                                  token_name(tokens[p].type) + " [" + tokens[p].text + "]"};
        }
    }

    if (p >= tokens.size() || tokens[p].type != TokenType::END) {
        throw SyntaxError{line_of_prev(), "Token 流缺少 END"};
    }
    if (p + 1 < tokens.size()) {
        throw SyntaxError{tokens[p + 1].line,
                          std::string("END 之后存在多余 Token: ") + token_name(tokens[p + 1].type)};
    }
    return result;
}
