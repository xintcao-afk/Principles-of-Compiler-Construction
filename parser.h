// ============================================================
// parser.h —— 2号 语法分析器 + 语义动作 接口
// 输入: 1号 lex() 产生的 Token 流 (vector<Token>, 末尾附 END)
// 输出: ParseResult{ vector<Subt>, vector<ParseWarning> }
// 错误策略: 结构错误抛 SyntaxError(带行号, 报错终止);
//           语义问题(时间越界/时间倒挂/标签不配对)记 warning, 不中断解析
// ============================================================
#ifndef SRT_PARSER_H
#define SRT_PARSER_H

#include <string>
#include <vector>

#include "common.h"

// 语法/结构错误: 由调用方(4号)捕获并提示行号
struct SyntaxError {
    int         line;
    std::string msg;
};

// 语义警告: 不中断解析, 保留字幕记录, 供调用方汇总提示
struct ParseWarning {
    int         line;
    std::string msg;
};

struct ParseResult {
    std::vector<Subt>         subs;      // 按输入顺序排列的字幕记录
    std::vector<ParseWarning> warnings;  // 按出现顺序排列的警告
};

// 把 12 字符 "hh:mm:ss,mmm" 解析成 Time; 只查形状不查数值范围(范围用 Time::valid())
bool parse_time(const std::string& text, Time& out);

// 语法分析 + 语义动作: 消费完整 Token 流(必须含 END)
// 结构错误(顺序错/缺字段/缺空行分隔/缺 END 等)抛 SyntaxError
// 时间字段越界、begin>=end、标签不配对、未知标签等只记 warning 并继续
ParseResult parse(const std::vector<Token>& tokens);

#endif // SRT_PARSER_H
