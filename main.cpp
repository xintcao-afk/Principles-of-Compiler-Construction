// ============================================================
// main.cpp —— 整链可执行入口（3号联调版，交给 4号集成/替换）
//   read_file_lines -> lex -> parse -> shift -> build_srt / build_html
// 编译（与 1、2 号联编，必须 -DLEXER_NO_MAIN 屏蔽 lexer.cpp 自带 main）:
//   g++ -std=c++17 -Wall -Wextra -DLEXER_NO_MAIN lexer.cpp parser.cpp shift.cpp main.cpp -o srttool
//   MSVC: cl /std:c++17 /EHsc /utf-8 /DLEXER_NO_MAIN lexer.cpp parser.cpp shift.cpp main.cpp /Fe:srttool.exe
//
// 编码约定: 程序内部所有字符串（命令行参数、标题、路径、HTML）统一 UTF-8。
//   Windows 下 argv 默认是系统 ANSI 代码页(GBK)，中文 --title 写进 UTF-8 HTML 会乱码；
//   因此 Windows 下用 GetCommandLineW + CommandLineToArgvW 取宽字符参数再转 UTF-8。
// ============================================================
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

// 注意: 1、2 号头文件必须放在 <windows.h> 之前，
// 否则 Windows 的 TEXT() 宏会把 common.h 里的枚举值 TEXT 改坏。
#include "common.h"
#include "parser.h"
#include "shift.h"

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#ifdef TEXT
#undef TEXT
#endif
#endif

namespace {

#ifdef _WIN32
std::string wide_to_utf8(const wchar_t* w) {
    if (!w) return std::string();
    int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, nullptr, 0, nullptr, nullptr);
    if (n <= 0) return std::string();
    std::string s(static_cast<size_t>(n), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w, -1, &s[0], n, nullptr, nullptr);
    s.resize(static_cast<size_t>(n - 1));
    return s;
}

// 取 UTF-8 的命令行参数（含 argv[0]）。
// Windows 下 CRT 的 argv 是 ANSI(GBK)，不能直接拼进 UTF-8 HTML；
// 这里用 GetCommandLineW 取 UTF-16 命令行，按 Windows 命令行引号规则自行拆分后转 UTF-8
// （不依赖 shell32/CommandLineToArgvW，MSVC 与 MinGW g++ 都能直接链接）。
std::vector<std::string> get_utf8_args() {
    std::vector<std::string> out;
    const wchar_t* raw = GetCommandLineW();
    if (!raw) return out;
    const std::wstring s(raw);
    const size_t n = s.size();
    size_t i = 0;
    while (i < n) {
        while (i < n && (s[i] == L' ' || s[i] == L'\t')) ++i;
        if (i >= n) break;
        std::wstring arg;
        bool in_quotes = false;
        while (i < n) {
            const wchar_t c = s[i];
            if (!in_quotes && (c == L' ' || c == L'\t')) break;
            if (c == L'\\') {
                size_t bs = 0;
                while (i < n && s[i] == L'\\') { ++bs; ++i; }
                if (i < n && s[i] == L'"') {
                    arg.append(bs / 2, L'\\');
                    if (bs % 2 == 1) { arg.push_back(L'"'); ++i; } // \" -> 字面引号
                    // 偶数个反斜杠: 反斜杠已输出，引号留给下一轮按开/闭引号处理
                } else {
                    arg.append(bs, L'\\');
                }
            } else if (c == L'"') {
                if (in_quotes && i + 1 < n && s[i + 1] == L'"') {
                    arg.push_back(L'"'); // "" -> 字面引号
                    i += 2;
                } else {
                    in_quotes = !in_quotes;
                    ++i;
                }
            } else {
                arg.push_back(c);
                ++i;
            }
        }
        out.push_back(wide_to_utf8(arg.c_str()));
    }
    return out;
}

// read_file_lines（1号）用窄字符路径 std::ifstream 打开，Windows 下按 ANSI(ACP) 解释；
// 这里把 UTF-8 路径转成 ACP 再传给它（中文路径可打开）。4号 IO 模块可改为 u8path/宽路径。
std::string path_to_ansi_for_read(const std::string& utf8) {
    int n = MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(), -1, nullptr, 0);
    if (n <= 0) return utf8;
    std::wstring w(static_cast<size_t>(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(), -1, &w[0], n);
    int m = WideCharToMultiByte(CP_ACP, 0, w.c_str(), -1, nullptr, 0, nullptr, nullptr);
    if (m <= 0) return utf8;
    std::string a(static_cast<size_t>(m), '\0');
    WideCharToMultiByte(CP_ACP, 0, w.c_str(), -1, &a[0], m, nullptr, nullptr);
    a.resize(static_cast<size_t>(m - 1));
    return a;
}
#endif

std::string path_for_read(const std::string& utf8_path) {
#ifdef _WIN32
    return path_to_ansi_for_read(utf8_path);
#else
    return utf8_path;
#endif
}

void print_usage(std::ostream& os) {
    os << "SRT 字幕解释器 · 整链工具（词法 -> 语法 -> 时间平移 -> SRT/HTML 输出）\n"
          "\n"
          "用法:\n"
          "  srttool <输入.srt> [选项]\n"
          "\n"
          "选项:\n"
          "  -s, --shift <秒>      整体平移秒数：正数延后、负数提前，可带小数（如 2、-1.5）\n"
          "      --shift-ms <毫秒> 以整数毫秒指定平移量（与 --shift 二选一）\n"
          "  -o, --out <文件>      写回 SRT 文件（默认保留样式标签，写 2 号规范化后的 raw）\n"
          "      --strip-tags      写回 SRT 时去掉全部样式标签（只输出纯文本 content）\n"
          "      --html <文件>     生成独立 HTML 样式预览\n"
          "      --title <标题>    HTML 页面标题（默认取输入文件名，支持中文）\n"
          "  -q, --quiet           不打印语义警告明细（仍会打印警告总数）\n"
          "  -h, --help            显示本帮助\n"
          "\n"
          "说明:\n"
          "  - 至少要指定 -o 或 --html 之一；可同时指定。\n"
          "  - 平移只改每条字幕的起止时间，正文、标签、序号原样保留。\n"
          "  - 平移后出现负时间或超过 9999:59:59,999 时整体报错退出，不写出半成品。\n"
          "\n"
          "示例:\n"
          "  srttool sample_tags.srt --shift 2 -o sample_tags_plus2.srt --html sample_tags_plus2.html\n"
          "  srttool subtitle.srt --shift 2 -o subtitle_plus2.srt --html subtitle_preview.html\n"
          "  srttool subtitle.srt --shift -1.5 -o subtitle_minus1.5.srt\n";
}

std::string base_name(const std::string& path) {
    size_t p = path.find_last_of("/\\");
    return p == std::string::npos ? path : path.substr(p + 1);
}

bool write_file(const std::string& path, const std::string& data) {
    // 统一按 UTF-8 路径打开（Windows 下 u8path 转宽字符，支持中文输出路径）
    std::ofstream out(std::filesystem::u8path(path), std::ios::binary | std::ios::trunc);
    if (!out) return false;
    out.write(data.data(), static_cast<std::streamsize>(data.size()));
    out.flush();
    return static_cast<bool>(out);
}

struct Options {
    std::string input;
    std::string out_srt;
    std::string out_html;
    std::string title;
    std::string shift_seconds;
    std::string shift_ms;
    bool has_shift_seconds = false;
    bool has_shift_ms = false;
    bool strip_tags = false;
    bool quiet = false;
    bool help = false;
};

// 解析命令行（args 全部为 UTF-8，args[0] 为程序名）；失败返回 false 并写 err
bool parse_args(const std::vector<std::string>& args, Options& opt, std::string& err) {
    auto need_value = [&](size_t& i, const std::string& name) -> std::string {
        if (i + 1 >= args.size()) {
            err = "选项 " + name + " 缺少参数";
            return std::string();
        }
        return args[++i];
    };

    for (size_t i = 1; i < args.size(); ++i) {
        const std::string& a = args[i];
        if (a == "-h" || a == "--help") {
            opt.help = true;
        } else if (a == "-s" || a == "--shift") {
            opt.shift_seconds = need_value(i, a);
            opt.has_shift_seconds = true;
            if (!err.empty()) return false;
        } else if (a == "--shift-ms") {
            opt.shift_ms = need_value(i, a);
            opt.has_shift_ms = true;
            if (!err.empty()) return false;
        } else if (a == "-o" || a == "--out") {
            opt.out_srt = need_value(i, a);
            if (!err.empty()) return false;
        } else if (a == "--html") {
            opt.out_html = need_value(i, a);
            if (!err.empty()) return false;
        } else if (a == "--title") {
            opt.title = need_value(i, a);
            if (!err.empty()) return false;
        } else if (a == "--strip-tags") {
            opt.strip_tags = true;
        } else if (a == "-q" || a == "--quiet") {
            opt.quiet = true;
        } else if (!a.empty() && a[0] == '-' && a.size() > 1) {
            err = "未知选项: " + a;
            return false;
        } else if (opt.input.empty()) {
            opt.input = a;
        } else {
            err = "多余的位置参数: " + a;
            return false;
        }
    }

    if (opt.help) return true;
    if (opt.input.empty()) {
        err = "缺少输入文件";
        return false;
    }
    if (opt.has_shift_seconds && opt.has_shift_ms) {
        err = "--shift 与 --shift-ms 只能指定一个";
        return false;
    }
    if (opt.out_srt.empty() && opt.out_html.empty()) {
        err = "至少要指定 -o <输出.srt> 或 --html <输出.html> 之一";
        return false;
    }
    return true;
}

} // namespace

int main(int argc, char** argv) {
    // ---- 统一取 UTF-8 参数（Windows 下不能直接用 GBK 的 argv 拼 HTML）----
    std::vector<std::string> args;
#ifdef _WIN32
    args = get_utf8_args();
#endif
    if (args.empty()) {
        args.reserve(static_cast<size_t>(argc));
        for (int i = 0; i < argc; ++i) args.emplace_back(argv[i]);
    }

    Options opt;
    std::string arg_err;
    if (!parse_args(args, opt, arg_err)) {
        std::cerr << "参数错误: " << arg_err << "\n\n";
        print_usage(std::cerr);
        return 2;
    }
    if (opt.help) {
        print_usage(std::cout);
        return 0;
    }

    // ---- 平移步长 ----
    long long delta_ms = 0;
    if (opt.has_shift_seconds) {
        if (!parse_shift_seconds(opt.shift_seconds, delta_ms)) {
            std::cerr << "参数错误: --shift 不是合法秒数（示例: 2、-1.5、+0.25），"
                         "或超出 ±9999:59:59,999 范围: [" << opt.shift_seconds << "]\n";
            return 2;
        }
    } else if (opt.has_shift_ms) {
        try {
            size_t used = 0;
            delta_ms = std::stoll(opt.shift_ms, &used, 10);
            if (used != opt.shift_ms.size() || delta_ms > SRT_MAX_MS || delta_ms < -SRT_MAX_MS) {
                std::cerr << "参数错误: --shift-ms 需为整数且在 ±" << SRT_MAX_MS
                          << " 范围内: [" << opt.shift_ms << "]\n";
                return 2;
            }
        } catch (const std::exception&) {
            std::cerr << "参数错误: --shift-ms 需为整数: [" << opt.shift_ms << "]\n";
            return 2;
        }
    }

    // ---- 整链: 读文件 -> 词法 -> 语法 ----
    const std::string source_name = base_name(opt.input);
    ParseResult result;
    try {
        std::vector<std::string> lines = read_file_lines(path_for_read(opt.input));
        std::vector<Token> tokens = lex(lines);
        result = parse(tokens);
    } catch (const LexError& e) {
        std::cerr << "词法错误: 第 " << e.line << " 行: " << e.msg << "\n";
        return 1;
    } catch (const SyntaxError& e) {
        std::cerr << "语法错误: 第 " << e.line << " 行: " << e.msg << "\n";
        return 1;
    } catch (const std::exception& e) {
        std::cerr << "读取失败: " << e.what() << "\n";
        return 1;
    }

    std::cout << "输入: " << opt.input << "\n";
    std::cout << "解析: " << result.subs.size() << " 条字幕, "
              << result.warnings.size() << " 条语义警告\n";
    if (!opt.quiet) {
        for (const ParseWarning& w : result.warnings) {
            std::cout << "  [警告] 第 " << w.line << " 行: " << w.msg << "\n";
        }
    }

    // ---- 时间平移 ----
    if (delta_ms != 0) {
        try {
            shift_subtitles_inplace(result.subs, delta_ms);
        } catch (const ShiftError& e) {
            if (e.sid >= 0) {
                std::cerr << "平移失败: SID " << e.sid << ": " << e.msg << "\n";
            } else {
                std::cerr << "平移失败: " << e.msg << "\n";
            }
            return 1;
        }
    }
    {
        char buf[64];
        long long abs_ms = delta_ms < 0 ? -delta_ms : delta_ms;
        std::snprintf(buf, sizeof(buf), "%s%lld.%03lld s (%s%lld ms)",
                      delta_ms < 0 ? "-" : "+",
                      abs_ms / 1000, abs_ms % 1000,
                      delta_ms < 0 ? "-" : "+", abs_ms);
        std::cout << "平移: " << (delta_ms == 0 ? std::string("未平移") : std::string(buf)) << "\n";
    }
    if (!result.subs.empty()) {
        std::cout << "时间范围: " << format_srt_time(result.subs.front().begin)
                  << " -> " << format_srt_time(result.subs.back().end) << "\n";
    }

    // ---- 写回 SRT ----
    if (!opt.out_srt.empty()) {
        const std::string srt = build_srt(result.subs, opt.strip_tags);
        if (!write_file(opt.out_srt, srt)) {
            std::cerr << "写出失败: 无法写入 " << opt.out_srt << "\n";
            return 1;
        }
        std::cout << "已写出 SRT: " << opt.out_srt << " (" << result.subs.size() << " 条, "
                  << (opt.strip_tags ? "纯文本/去标签" : "保留样式标签 raw") << ")\n";
    }

    // ---- 生成 HTML 预览 ----
    if (!opt.out_html.empty()) {
        const std::string title = opt.title.empty() ? source_name : opt.title;
        const std::string html = build_html(result.subs, title, delta_ms, source_name);
        if (!write_file(opt.out_html, html)) {
            std::cerr << "写出失败: 无法写入 " << opt.out_html << "\n";
            return 1;
        }
        std::cout << "已写出 HTML: " << opt.out_html << " (" << html.size() << " 字节)\n";
    }

    return 0;
}
