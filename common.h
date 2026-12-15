// ============================================================
// common.h —— 全组公共契约（1号起草定稿 2026-12-15）
// 内容: Token 定义 / 错误类型 / 词法器入口 / time·subt 数据结构建议稿
// 规则: 各模块统一 #include "common.h"; 改这里必须全组知情, 不要各改各的副本
// ============================================================
#ifndef SRT_COMMON_H
#define SRT_COMMON_H

#include <string>
#include <vector>

// ---------- Token: 1号词法器 → 2号语法分析器 的输出契约 ----------
enum class TokenType { SID, TIME, ARROW, BLANK, TEXT, TAG_OPEN, TAG_CLOSE, END };

struct Token {
    TokenType   type;
    std::string text;   // 各 type 的 text 约定见 接口说明.md 第 2 节
    int         line;   // 起始行号(从 1 起), 报错定位用
};

inline const char* token_name(TokenType t) {
    switch (t) {
        case TokenType::SID:       return "SID";
        case TokenType::TIME:      return "TIME";
        case TokenType::ARROW:     return "ARROW";
        case TokenType::BLANK:     return "BLANK";
        case TokenType::TEXT:      return "TEXT";
        case TokenType::TAG_OPEN:  return "TAG_OPEN";
        case TokenType::TAG_CLOSE: return "TAG_CLOSE";
        case TokenType::END:       return "END";
    }
    return "?";
}

// ---------- 错误类型 ----------
struct LexError {
    int         line;
    std::string msg;
};

// ---------- 词法器入口(1号, 已实现于 lexer.cpp) ----------
// 输入: 按行切好的源文件(调用方负责读文件/去'\r'/去BOM, read_file_lines 已实现)
// 输出: Token 流, 末尾附一个 END
// 异常: 非法输入抛 LexError(带行号); 当前策略 = 报错终止
std::vector<Token> lex(const std::vector<std::string>& lines);

// 文件读取(定义暂在 lexer.cpp, 集成时移入 4号的 IO 模块)
// 处理: 去 '\r'(CRLF)、去 UTF-8 BOM; 末尾无换行的最后一行也能收
std::vector<std::string> read_file_lines(const std::string& path);

// ---------- time / subt 数据结构(建议稿: 2号/3号可调整, 改动需全组同步) ----------
struct Time {
    int hour = 0, minute = 0, second = 0, msecond = 0;

    // 全组核心约定: 时间一律转总毫秒(long long)做整数运算。
    // 平移/比较/进位借位都在毫秒域完成, 输出时再转回时分秒 —— 3号平移照此实现
    long long to_ms() const {
        return (static_cast<long long>(hour) * 3600 + minute * 60 + second) * 1000
             + msecond;
    }
    static Time from_ms(long long ms) {
        Time t;
        t.msecond = static_cast<int>(ms % 1000); ms /= 1000;
        t.second  = static_cast<int>(ms % 60);   ms /= 60;
        t.minute  = static_cast<int>(ms % 60);   ms /= 60;
        t.hour    = static_cast<int>(ms);
        return t;
    }
    // 语义合法性(项目文档要求): 分 0-59, 秒 0-59, 毫秒 0-999, 时 >= 0
    bool valid() const {
        return minute >= 0 && minute <= 59
            && second >= 0 && second <= 59
            && msecond >= 0 && msecond <= 999
            && hour >= 0;
    }
};

// ---------- 样式分段(选做: 2号解析标签得到, 3号 HTML 预览使用) ----------
struct StyleRun {
    std::string text;               // 本段文本(可含 '\n', 与原文空格一致)
    int         font_size = 5;      // 默认 5 号
    std::string color     = "black";// 默认黑色
    bool        italic    = false;  // 斜体(<i>), 与 font/color 独立共存
};

struct Subt {
    int         sid = 0;
    Time        begin, end;
    std::string content;   // 必做: 去标签正文, 多行以 '\n' 连接; 空格/换行原样保留
    // ---- 以下两项为 2号选做扩展(向后兼容, 旧代码只用到 content 不受影响) ----
    std::vector<StyleRun> runs; // 与 content 等价的样式分段: 默认值已解析(5号/黑/非斜体), 含普通文本段
    std::string raw;            // 规范化后的原始内容(保留标签, 标签内空白已去), 供 SRT 写回; 无标签时 == content
};

#endif // SRT_COMMON_H
