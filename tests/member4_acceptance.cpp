// ============================================================
// tests/member4_acceptance.cpp —— 4号成员独立验收程序（C++17）
//
// 用途：
//   1. 重新运行 lextest / parsertest / shifttest 三个内置自测；
//   2. 重新运行 sample_tags.srt 与 subtitle.srt 的 --shift 2 整链；
//   3. 独立解析生成的 SRT 与 HTML，不依赖 1/2/3 号的自测代码；
//   4. 覆盖边界与失败路径，检查退出码和“不产生半成品”；
//   5. 输出 output/member4_test_summary.json 与
//      output/logs/member4_acceptance.txt，供 5 号报告引用。
//
// 运行前提：
//   - 已经编译出 build/ 下的 srttool、lextest、parsertest、shifttest；
//   - 在本程序所在仓库根目录执行（或从 build/ 目录执行，程序会向上找根目录）；
//   - 若用 MinGW 动态链接，运行前把 MinGW 的 bin 加入 PATH。
//
// 编译：
//   g++ -std=c++17 -Wall -Wextra tests/member4_acceptance.cpp -o build/member4_acceptance.exe
//   MSVC: cl /nologo /std:c++17 /EHsc /utf-8 tests/member4_acceptance.cpp /Fe:build\member4_acceptance.exe /Fo:build
// ============================================================

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#else
#include <sys/wait.h>
#endif

namespace fs = std::filesystem;

namespace {

#ifdef _WIN32
const char* const EXE_SUFFIX = ".exe";
#else
const char* const EXE_SUFFIX = "";
#endif

fs::path ROOT;
fs::path BUILD_DIR;
fs::path OUTPUT_DIR;
fs::path LOGS_DIR;
fs::path EDGE_DIR;

struct CheckRow {
    std::string name;
    bool ok;
    std::string detail;
};

struct Checks {
    std::vector<CheckRow> rows;
    int failed = 0;

    void check(const std::string& name, bool ok, const std::string& detail = "") {
        if (!ok) {
            ++failed;
        }
        rows.push_back({name, ok, ok ? std::string() : detail});
        std::cout << (ok ? "[PASS] " : "[FAIL] ") << name << "\n";
        if (!ok && !detail.empty()) {
            std::cout << "        " << detail << "\n";
        }
    }

    int passed() const {
        return static_cast<int>(rows.size()) - failed;
    }
};

std::string normalize_newlines(const std::string& s) {
    std::string out;
    out.reserve(s.size());
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '\r') {
            if (i + 1 < s.size() && s[i + 1] == '\n') {
                ++i;
            }
            out.push_back('\n');
        } else {
            out.push_back(s[i]);
        }
    }
    return out;
}

std::string trim(const std::string& s) {
    size_t a = 0;
    size_t b = s.size();
    const char* ws = " \t\r\n";
    while (a < b && std::strchr(ws, s[a]) != nullptr) {
        ++a;
    }
    while (b > a && std::strchr(ws, s[b - 1]) != nullptr) {
        --b;
    }
    return s.substr(a, b - a);
}

std::vector<std::string> split_lines(const std::string& s) {
    std::vector<std::string> lines;
    size_t start = 0;
    for (;;) {
        const size_t p = s.find('\n', start);
        if (p == std::string::npos) {
            lines.push_back(s.substr(start));
            break;
        }
        lines.push_back(s.substr(start, p - start));
        start = p + 1;
    }
    return lines;
}

bool read_file(const fs::path& path, std::string& out) {
    std::ifstream in;
    in.open(path, std::ios::binary);
    if (!in) {
        return false;
    }
    std::ostringstream ss;
    ss << in.rdbuf();
    out = ss.str();
    return true;
}

bool write_text_lf(const fs::path& path, const std::string& text) {
    std::ofstream out;
    out.open(path, std::ios::binary | std::ios::trunc);
    if (!out) {
        return false;
    }
    out.write(text.data(), static_cast<std::streamsize>(text.size()));
    return static_cast<bool>(out);
}

std::string read_text_norm(const fs::path& path) {
    std::string s;
    if (!read_file(path, s)) {
        return std::string();
    }
    return normalize_newlines(s);
}

bool contains(const std::string& s, const std::string& needle) {
    return s.find(needle) != std::string::npos;
}

size_t count_occ(const std::string& s, const std::string& needle) {
    if (needle.empty()) {
        return 0;
    }
    size_t n = 0;
    size_t pos = 0;
    while ((pos = s.find(needle, pos)) != std::string::npos) {
        ++n;
        pos += needle.size();
    }
    return n;
}

std::string tail_text(const std::string& s, size_t n) {
    return s.size() <= n ? s : s.substr(s.size() - n);
}

int count_warning_lines(const std::string& text) {
    int n = 0;
    for (const std::string& line : split_lines(normalize_newlines(text))) {
        if (trim(line).rfind("[警告]", 0) == 0) {
            ++n;
        }
    }
    return n;
}

std::string json_escape(const std::string& s) {
    std::string out;
    for (unsigned char c : s) {
        switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\b': out += "\\b"; break;
            case '\f': out += "\\f"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (c < 0x20) {
                    char buf[8];
                    std::snprintf(buf, sizeof(buf), "\\u%04x", static_cast<unsigned int>(c));
                    out += buf;
                } else {
                    out.push_back(static_cast<char>(c));
                }
        }
    }
    return out;
}

bool is_valid_utf8(const std::string& s) {
    const size_t n = s.size();
    size_t i = 0;
    while (i < n) {
        const unsigned char c = static_cast<unsigned char>(s[i]);
        if (c < 0x80) {
            ++i;
            continue;
        }
        int need = 0;
        unsigned int cp = 0;
        if (c >= 0xC2 && c <= 0xDF) {
            need = 1;
            cp = c & 0x1F;
        } else if (c >= 0xE0 && c <= 0xEF) {
            need = 2;
            cp = c & 0x0F;
        } else if (c >= 0xF0 && c <= 0xF4) {
            need = 3;
            cp = c & 0x07;
        } else {
            return false;
        }
        if (i + static_cast<size_t>(need) >= n) {
            return false;
        }
        for (int j = 1; j <= need; ++j) {
            const unsigned char cc = static_cast<unsigned char>(s[i + static_cast<size_t>(j)]);
            if ((cc & 0xC0) != 0x80) {
                return false;
            }
            cp = (cp << 6) | (cc & 0x3F);
        }
        if (need == 2 && cp < 0x800) {
            return false;
        }
        if (need == 3 && (cp < 0x10000 || cp > 0x10FFFF)) {
            return false;
        }
        if (cp >= 0xD800 && cp <= 0xDFFF) {
            return false;
        }
        i += static_cast<size_t>(need) + 1;
    }
    return true;
}

#ifdef _WIN32
std::wstring utf8_to_wide(const std::string& s) {
    if (s.empty()) {
        return std::wstring();
    }
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
    if (n <= 0) {
        return std::wstring();
    }
    std::wstring w(static_cast<size_t>(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), w.data(), n);
    return w;
}

fs::path P(const std::string& utf8_path) {
    return fs::path(utf8_to_wide(utf8_path));
}

std::wstring quote_arg_wide(const std::wstring& arg) {
    // Windows CreateProcess 命令行通用加引号规则。
    bool need_quote = arg.empty();
    for (wchar_t c : arg) {
        if (c == L' ' || c == L'\t' || c == L'"') {
            need_quote = true;
            break;
        }
    }
    if (!need_quote) {
        return arg;
    }
    std::wstring out;
    out.push_back(L'"');
    size_t backslashes = 0;
    for (wchar_t c : arg) {
        if (c == L'\\') {
            ++backslashes;
        } else if (c == L'"') {
            out.append(backslashes * 2 + 1, L'\\');
            out.push_back(L'"');
            backslashes = 0;
        } else {
            out.append(backslashes, L'\\');
            backslashes = 0;
            out.push_back(c);
        }
    }
    out.append(backslashes * 2, L'\\');
    out.push_back(L'"');
    return out;
}
#else
fs::path P(const std::string& utf8_path) {
    return fs::path(utf8_path);
}

std::string quote_sh(const std::string& s) {
    std::string out = "'";
    for (char c : s) {
        if (c == '\'') {
            out += "'\\''";
        } else {
            out.push_back(c);
        }
    }
    out.push_back('\'');
    return out;
}
#endif

fs::path find_repo_root() {
    fs::path p = fs::current_path();
    for (int i = 0; i < 12; ++i) {
        std::error_code ec;
        if (fs::exists(p / "sample_tags.srt", ec) && fs::exists(p / "subtitle.srt", ec)) {
            return p;
        }
        if (!p.has_parent_path()) {
            break;
        }
        const fs::path parent = p.parent_path();
        if (parent == p) {
            break;
        }
        p = parent;
    }
    return fs::path();
}

std::string now_local_iso() {
    const std::time_t tt = std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());
    std::tm tm{};
#ifdef _WIN32
    localtime_s(&tm, &tt);
#else
    localtime_r(&tt, &tm);
#endif
    char buf[64];
    std::strftime(buf, sizeof(buf), "%Y-%m-%dT%H:%M:%S", &tm);
    return std::string(buf);
}

std::string compiler_name() {
#if defined(_MSC_VER)
    return "MSVC " + std::to_string(_MSC_VER);
#elif defined(__clang__)
    return std::string("Clang ") + __clang_version__;
#elif defined(__GNUC__)
    return std::string("GCC ") + __VERSION__;
#else
    return "unknown C++ compiler";
#endif
}

std::string platform_name() {
#ifdef _WIN32
    return "Windows";
#else
    return "POSIX";
#endif
}

bool path_exists(const std::string& rel) {
    std::error_code ec;
    return fs::exists(ROOT / P(rel), ec);
}

void remove_if_exists(const std::string& rel) {
    std::error_code ec;
    fs::remove(ROOT / P(rel), ec);
}

struct RunResult {
    int code = 0;
    std::string text;
};

RunResult run_program(const std::string& exe_name,
                       const std::vector<std::string>& args,
                       const std::string& log_name) {
    const std::string exe_rel = "build/" + exe_name + EXE_SUFFIX;
    const std::string log_rel = "output/logs/" + log_name;
    std::string display = exe_rel;
    for (const std::string& a : args) {
        display += " " + a;
    }

    auto make_log = [&](int code, const std::string& out) {
        const std::string combined =
            "> " + display + "\nexit=" + std::to_string(code) + "\n\n" + out + "\n";
        write_text_lf(ROOT / P(log_rel), combined);
    };

    std::error_code ec;
    if (!fs::exists(ROOT / P(exe_rel), ec)) {
        const std::string msg = "missing executable: " + exe_rel;
        make_log(127, msg);
        return {127, msg};
    }

    int code = -1;
#ifdef _WIN32
    // 直接 CreateProcessW，避免 cmd 把 "build/srttool.exe" 中的 '/' 当成开关，
    // 也避免经 shell 时中文参数/空格的引号问题。
    const std::wstring exe_abs_w = (ROOT / P(exe_rel)).wstring();
    const std::wstring log_abs_w = (ROOT / P(log_rel)).wstring();
    std::wstring cmdline = quote_arg_wide(exe_abs_w);
    for (const std::string& a : args) {
        cmdline += L" ";
        cmdline += quote_arg_wide(utf8_to_wide(a));
    }
    std::vector<wchar_t> cmdline_buf(cmdline.begin(), cmdline.end());
    cmdline_buf.push_back(L'\0');

    SECURITY_ATTRIBUTES sa{};
    sa.nLength = sizeof(sa);
    sa.bInheritHandle = TRUE;
    HANDLE h_in = CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                              &sa, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    HANDLE h_log = CreateFileW(log_abs_w.c_str(), GENERIC_WRITE,
                               FILE_SHARE_READ | FILE_SHARE_WRITE, &sa,
                               CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h_in != INVALID_HANDLE_VALUE && h_log != INVALID_HANDLE_VALUE) {
        STARTUPINFOW si{};
        si.cb = sizeof(si);
        si.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
        si.wShowWindow = SW_HIDE;
        si.hStdInput = h_in;
        si.hStdOutput = h_log;
        si.hStdError = h_log;
        PROCESS_INFORMATION pi{};
        const BOOL ok = CreateProcessW(exe_abs_w.c_str(), cmdline_buf.data(),
                                       nullptr, nullptr, TRUE, CREATE_NO_WINDOW,
                                       nullptr, nullptr, &si, &pi);
        if (ok) {
            WaitForSingleObject(pi.hProcess, INFINITE);
            DWORD ec = 0;
            GetExitCodeProcess(pi.hProcess, &ec);
            code = static_cast<int>(ec);
            CloseHandle(pi.hThread);
            CloseHandle(pi.hProcess);
        }
    }
    if (h_in != INVALID_HANDLE_VALUE) {
        CloseHandle(h_in);
    }
    if (h_log != INVALID_HANDLE_VALUE) {
        CloseHandle(h_log);
    }
#else
    std::string cmd = quote_sh(exe_rel);
    for (const std::string& a : args) {
        cmd += " " + quote_sh(a);
    }
    cmd += " > " + quote_sh(log_rel) + " 2>&1";
    const int status = std::system(cmd.c_str());
    code = (WIFEXITED(status) ? WEXITSTATUS(status) : -1);
#endif

    std::string out;
    if (read_file(ROOT / P(log_rel), out)) {
        out = normalize_newlines(out);
    } else {
        out.clear();
    }
    make_log(code, out);
    return {code, out};
}

long long to_ms(int h, int m, int s, int ms) {
    return ((static_cast<long long>(h) * 60 + m) * 60 + s) * 1000 + ms;
}

bool parse_time_line(const std::string& line, long long& begin, long long& end) {
    int h1 = 0, m1 = 0, s1 = 0, ms1 = 0;
    int h2 = 0, m2 = 0, s2 = 0, ms2 = 0;
    int consumed = 0;
    const int n = std::sscanf(line.c_str(), "%d:%d:%d,%d --> %d:%d:%d,%d%n",
                              &h1, &m1, &s1, &ms1, &h2, &m2, &s2, &ms2, &consumed);
    if (n != 8 || consumed != static_cast<int>(line.size())) {
        return false;
    }
    begin = to_ms(h1, m1, s1, ms1);
    end = to_ms(h2, m2, s2, ms2);
    return true;
}

struct Block {
    int sid = 0;
    long long begin = 0;
    long long end = 0;
    std::string body;
};

bool parse_srt(const fs::path& path, std::vector<Block>& blocks, std::string& err) {
    std::string raw;
    if (!read_file(path, raw)) {
        err = "无法读取文件";
        return false;
    }
    if (raw.size() >= 3 && static_cast<unsigned char>(raw[0]) == 0xEF &&
        static_cast<unsigned char>(raw[1]) == 0xBB && static_cast<unsigned char>(raw[2]) == 0xBF) {
        raw.erase(0, 3);
    }
    raw = normalize_newlines(raw);
    const std::vector<std::string> lines = split_lines(raw);
    size_t i = 0;
    for (;;) {
        while (i < lines.size() && trim(lines[i]).empty()) {
            ++i;
        }
        if (i >= lines.size()) {
            break;
        }
        const std::string sid_text = trim(lines[i]);
        if (sid_text.empty()) {
            err = "SID 为空";
            return false;
        }
        long long sid = 0;
        for (char ch : sid_text) {
            if (ch < '0' || ch > '9') {
                err = "SID 不是纯数字: " + sid_text;
                return false;
            }
            sid = sid * 10 + (ch - '0');
            if (sid > 1000000000LL) {
                err = "SID 过大: " + sid_text;
                return false;
            }
        }
        ++i;
        if (i >= lines.size()) {
            err = "缺时间行";
            return false;
        }
        long long begin = 0;
        long long end = 0;
        if (!parse_time_line(trim(lines[i]), begin, end)) {
            err = "时间行格式不对: " + lines[i];
            return false;
        }
        ++i;
        std::vector<std::string> body_lines;
        while (i < lines.size() && !trim(lines[i]).empty()) {
            body_lines.push_back(lines[i]);
            ++i;
        }
        std::string body;
        for (size_t k = 0; k < body_lines.size(); ++k) {
            if (k != 0) {
                body.push_back('\n');
            }
            body += body_lines[k];
        }
        blocks.push_back({static_cast<int>(sid), begin, end, body});
    }
    return true;
}

std::string plain_body(const std::string& body) {
    std::string out;
    out.reserve(body.size());
    bool in_tag = false;
    for (char c : body) {
        if (in_tag) {
            if (c == '>') {
                in_tag = false;
            }
        } else if (c == '<') {
            in_tag = true;
        } else {
            out.push_back(c);
        }
    }
    return out;
}

size_t count_cards(const std::string& html) {
    return count_occ(html, "<li class=\"sub\" id=\"sub-");
}

std::string html_section(const std::string& html, int sid) {
    const std::string marker = "<li class=\"sub\" id=\"sub-" + std::to_string(sid) + "\">";
    const size_t p = html.find(marker);
    if (p == std::string::npos) {
        return std::string();
    }
    const size_t q = html.find("</li>", p);
    if (q == std::string::npos) {
        return std::string();
    }
    return html.substr(p, q + 5 - p);
}

void write_summary(const Checks& c, const std::string& generated_at) {
    std::ostringstream js;
    js << "{\n";
    js << "  \"generated_at\": \"" << json_escape(generated_at) << "\",\n";
    js << "  \"root\": \".\",\n";
    js << "  \"language\": \"C++17\",\n";
    js << "  \"compiler\": \"" << json_escape(compiler_name()) << "\",\n";
    js << "  \"platform\": \"" << json_escape(platform_name()) << "\",\n";
    js << "  \"total\": " << c.rows.size() << ",\n";
    js << "  \"passed\": " << c.passed() << ",\n";
    js << "  \"failed\": " << c.failed << ",\n";
    js << "  \"checks\": [\n";
    for (size_t i = 0; i < c.rows.size(); ++i) {
        const CheckRow& row = c.rows[i];
        js << "    {\n";
        js << "      \"name\": \"" << json_escape(row.name) << "\",\n";
        js << "      \"status\": \"" << (row.ok ? "PASS" : "FAIL") << "\",\n";
        js << "      \"detail\": \"" << json_escape(row.ok ? std::string() : row.detail) << "\"\n";
        js << "    }" << (i + 1 == c.rows.size() ? "" : ",") << "\n";
    }
    js << "  ]\n}\n";
    write_text_lf(OUTPUT_DIR / "member4_test_summary.json", js.str());
}

void write_text_report(const Checks& c, const std::string& generated_at) {
    const char* groups[][2] = {
        {"基线自测", "B"},
        {"主链与回读", "M|R"},
        {"SRT 独立核对", "S"},
        {"HTML 独立核对", "H"},
        {"边界与失败路径", "E"},
    };
    std::vector<std::string> lines;
    lines.push_back("4号成员独立验收输出");
    lines.push_back("生成时间: " + generated_at);
    lines.push_back("语言: C++17  编译器: " + compiler_name() + "  平台: " + platform_name());
    lines.push_back("检查项: " + std::to_string(c.rows.size()) +
                    "  通过: " + std::to_string(c.passed()) +
                    "  失败: " + std::to_string(c.failed));
    lines.push_back("");

    for (const auto& group : groups) {
        lines.push_back(std::string("== ") + group[0] + " ==");
        const std::string prefixes = group[1];
        for (const CheckRow& row : c.rows) {
            bool match = false;
            size_t start = 0;
            while (start <= prefixes.size()) {
                const size_t p = prefixes.find('|', start);
                const std::string prefix = prefixes.substr(start, p == std::string::npos ? std::string::npos : p - start);
                if (!prefix.empty() && row.name.rfind(prefix, 0) == 0) {
                    match = true;
                    break;
                }
                if (p == std::string::npos) {
                    break;
                }
                start = p + 1;
            }
            if (!match) {
                continue;
            }
            std::string line = std::string("[") + (row.ok ? "PASS" : "FAIL") + "] " + row.name;
            if (!row.ok && !row.detail.empty()) {
                line += "\n        " + row.detail;
            }
            lines.push_back(line);
        }
        lines.push_back("");
    }
    lines.push_back(std::string("结果: ") + (c.failed == 0 ? "PASS" : "FAIL"));

    std::string text;
    for (size_t i = 0; i < lines.size(); ++i) {
        if (i != 0) {
            text.push_back('\n');
        }
        text += lines[i];
    }
    text.push_back('\n');
    write_text_lf(LOGS_DIR / "member4_acceptance.txt", text);
}

void check_shift_pair(Checks& c,
                      const std::string& label,
                      const std::vector<Block>& before,
                      const std::vector<Block>& after,
                      long long delta) {
    c.check(label + " 块数一致", before.size() == after.size());
    bool sid_ok = before.size() == after.size();
    if (sid_ok) {
        for (size_t i = 0; i < before.size(); ++i) {
            if (before[i].sid != after[i].sid) {
                sid_ok = false;
                break;
            }
        }
    }
    c.check(label + " SID 序列一致", sid_ok);
    if (before.size() != after.size()) {
        return;
    }
    bool times_ok = true;
    bool body_ok = true;
    for (size_t i = 0; i < before.size(); ++i) {
        if (after[i].begin - before[i].begin != delta || after[i].end - before[i].end != delta) {
            times_ok = false;
        }
        if (plain_body(after[i].body) != plain_body(before[i].body)) {
            body_ok = false;
        }
    }
    c.check(label + " 每条起止时间恰好 +" + std::to_string(delta) + "ms", times_ok);
    c.check(label + " 去标签正文逐块一致", body_ok);
}

}  // namespace

int main() {
    ROOT = find_repo_root();
    if (ROOT.empty()) {
        std::cerr << "无法找到仓库根目录（需要同时存在 sample_tags.srt 和 subtitle.srt）。\n";
        return 2;
    }
    std::error_code ec;
    fs::current_path(ROOT, ec);
    BUILD_DIR = ROOT / "build";
    OUTPUT_DIR = ROOT / "output";
    LOGS_DIR = OUTPUT_DIR / "logs";
    EDGE_DIR = OUTPUT_DIR / "edge";
    fs::create_directories(LOGS_DIR, ec);
    fs::create_directories(EDGE_DIR, ec);

    const std::string generated_at = now_local_iso();
    Checks c;

    const std::string sample_out = "output/sample_tags_plus2.srt";
    const std::string sample_html = "output/sample_tags_plus2.html";
    const std::string sub_out = "output/subtitle_plus2.srt";
    const std::string sub_html = "output/subtitle_plus2_preview.html";

    // ------------------------------------------------------------------
    // 1. 基线自测
    // ------------------------------------------------------------------
    std::cout << "\n== 1. 基线自测 ==\n";
    RunResult r = run_program("lextest", {}, "lextest.txt");
    c.check("B1 lextest 退出码 0", r.code == 0, "exit=" + std::to_string(r.code));
    c.check("B1 lextest 用例 3b 通过（序号行尾随空格）",
            contains(r.text, "用例3b 序号行尾随空格: 通过"), tail_text(r.text, 500));
    c.check("B1 lextest 用例 5 通过（正文小于号与标签并存）",
            contains(r.text, "用例5 正文小于号: 通过"), tail_text(r.text, 500));
    c.check("B1 lextest 文本无失败标记",
            !contains(r.text, "失败") && !contains(r.text, "未按预期报错"), tail_text(r.text, 500));

    r = run_program("parsertest", {}, "parsertest.txt");
    c.check("B2 parsertest 退出码 0", r.code == 0, "exit=" + std::to_string(r.code));
    c.check("B2 parsertest 34 项全过", contains(r.text, "通过 34 项, 失败 0 项"));
    c.check("B2 parsertest PASS 行数=34 且无 FAIL",
            count_occ(r.text, "[PASS]") == 34 && !contains(r.text, "[FAIL]"));

    r = run_program("shifttest", {}, "shifttest.txt");
    c.check("B3 shifttest 退出码 0", r.code == 0, "exit=" + std::to_string(r.code));
    c.check("B3 shifttest 68 项全过", contains(r.text, "通过 68 项, 失败 0 项"));
    c.check("B3 shifttest PASS 行数=68 且无 FAIL",
            count_occ(r.text, "[PASS]") == 68 && !contains(r.text, "[FAIL]"));

    // ------------------------------------------------------------------
    // 2. 主链 +2s
    // ------------------------------------------------------------------
    std::cout << "\n== 2. 主链 +2s ==\n";
    r = run_program("srttool",
                    {"sample_tags.srt", "--shift", "2", "-o", sample_out, "--html", sample_html},
                    "run_sample_plus2.txt");
    c.check("M1 sample_tags +2s 退出码 0", r.code == 0, "exit=" + std::to_string(r.code));
    c.check("M1 sample_tags 解析 6 条/0 警告", contains(r.text, "解析: 6 条字幕, 0 条语义警告"));
    c.check("M1 sample_tags 平移 +2000ms", contains(r.text, "平移: +2.000 s (+2000 ms)"));
    c.check("M1 sample_tags 时间范围 03,000 -> 52,000",
            contains(r.text, "时间范围: 00:00:03,000 -> 00:00:52,000"));
    c.check("M1 sample_tags 日志无语义警告", !contains(r.text, "[警告]"));

    r = run_program("srttool",
                    {"subtitle.srt", "--shift", "2", "-o", sub_out, "--html", sub_html},
                    "run_subtitle_plus2.txt");
    c.check("M2 subtitle +2s 退出码 0", r.code == 0, "exit=" + std::to_string(r.code));
    c.check("M2 subtitle 解析 1309 条/90 警告", contains(r.text, "解析: 1309 条字幕, 90 条语义警告"));
    c.check("M2 subtitle 平移 +2000ms", contains(r.text, "平移: +2.000 s (+2000 ms)"));
    c.check("M2 subtitle 时间范围 03,000 -> 01:54:06,900",
            contains(r.text, "时间范围: 00:00:03,000 -> 01:54:06,900"));
    c.check("M2 subtitle 打印 90 条警告明细", count_warning_lines(r.text) == 90);

    r = run_program("parsertest", {sample_out}, "readback_sample_plus2.txt");
    c.check("R1 回读 sample 退出码 0", r.code == 0, "exit=" + std::to_string(r.code));
    c.check("R1 回读 sample 6 块/0 警告", contains(r.text, "共 6 块, 0 条警告"));
    c.check("R1 回读 sample 分段不变量通过",
            contains(r.text, "分段不变式") && contains(r.text, "全部通过"));

    r = run_program("parsertest", {sub_out}, "readback_subtitle_plus2.txt");
    c.check("R2 回读 subtitle 退出码 0", r.code == 0, "exit=" + std::to_string(r.code));
    c.check("R2 回读 subtitle 1309 块/90 警告", contains(r.text, "共 1309 块, 90 条警告"));
    c.check("R2 回读 subtitle 分段不变量通过",
            contains(r.text, "分段不变式") && contains(r.text, "全部通过"));

    // ------------------------------------------------------------------
    // 3. 独立核对 SRT
    // ------------------------------------------------------------------
    std::cout << "\n== 3. 独立核对 SRT ==\n";
    std::vector<Block> before_sample;
    std::vector<Block> after_sample;
    std::vector<Block> before_sub;
    std::vector<Block> after_sub;
    std::string parse_err;
    bool p1 = parse_srt(ROOT / P("sample_tags.srt"), before_sample, parse_err);
    bool p2 = parse_srt(ROOT / P(sample_out), after_sample, parse_err);
    bool p3 = parse_srt(ROOT / P("subtitle.srt"), before_sub, parse_err);
    bool p4 = parse_srt(ROOT / P(sub_out), after_sub, parse_err);
    if (!(p1 && p2 && p3 && p4)) {
        c.check("S0 独立解析 SRT", false, parse_err);
    }
    check_shift_pair(c, "S1 sample_tags", before_sample, after_sample, 2000);
    check_shift_pair(c, "S2 subtitle", before_sub, after_sub, 2000);

    if (!after_sample.empty()) {
        c.check("S1 sample 首块 = 03,000 → 27,000",
                after_sample[0].begin == 3000 && after_sample[0].end == 27000);
        c.check("S1 sample 末块终点 = 52,000", after_sample.back().end == 52000);
    }
    if (!after_sub.empty()) {
        c.check("S2 subtitle 首块起点 = 03,000", after_sub[0].begin == 3000);
        c.check("S2 subtitle 末块终点 = 01:54:06,900", after_sub.back().end == 6846900);
        if (after_sub.size() > 21) {
            c.check("S2 SID21 时间倒挂仍保留",
                    after_sub[21].begin > after_sub[21].end);
        }
    }

    for (const auto& item : std::vector<std::pair<std::string, std::string>>{
             {"S3 sample", sample_out}, {"S4 subtitle", sub_out}}) {
        const std::string& label = item.first;
        std::string raw;
        const bool got = read_file(ROOT / P(item.second), raw);
        const bool utf8_ok = got && is_valid_utf8(raw);
        const bool no_bom = !(raw.size() >= 3 &&
                              static_cast<unsigned char>(raw[0]) == 0xEF &&
                              static_cast<unsigned char>(raw[1]) == 0xBB &&
                              static_cast<unsigned char>(raw[2]) == 0xBF);
        c.check(label + " 为合法 UTF-8 无 BOM", utf8_ok && no_bom);
        c.check(label + " 使用 LF 换行", got && raw.find('\r') == std::string::npos);
        c.check(label + " 文件末尾恰好一个换行",
                got && !raw.empty() && raw.back() == '\n' &&
                    (raw.size() < 2 || raw[raw.size() - 2] != '\n'));
    }

    if (path_exists(sample_out)) {
        const std::string sample_text = read_text_norm(ROOT / P(sample_out));
        c.check("S5 sample 写回标签规范化",
                contains(sample_text, "<color=red>default size red</fc>") &&
                    contains(sample_text, "<font=3,color=red>sub\ntitle</fc> tag spans lines,") &&
                    !contains(sample_text, "< color=red>") &&
                    !contains(sample_text, "<font=3,\ncolor=red>"));
    }

    // ------------------------------------------------------------------
    // 4. 独立核对 HTML
    // ------------------------------------------------------------------
    std::cout << "\n== 4. 独立核对 HTML ==\n";
    if (path_exists(sample_html) && path_exists(sub_html)) {
        const std::string hs = read_text_norm(ROOT / P(sample_html));
        const std::string hb = read_text_norm(ROOT / P(sub_html));

        c.check("H1 sample HTML 6 张卡片", count_cards(hs) == 6);
        c.check("H1 sample HTML 页眉（条数/范围/平移/来源）",
                contains(hs, "6 条字幕") &&
                    contains(hs, "00:00:03,000 → 00:00:52,000") &&
                    contains(hs, "+2.000 s (+2000 ms)") &&
                    contains(hs, "来源 <code>sample_tags.srt</code>"));
        c.check("H1 sample HTML 标题/页名",
                contains(hs, "<title>sample_tags.srt</title>") &&
                    contains(hs, "<h1>sample_tags.srt</h1>"));
        c.check("H1 HTML 使用 pre-wrap 保留空格换行", contains(hs, "white-space:pre-wrap"));

        const std::string s0 = html_section(hs, 0);
        const std::string s2 = html_section(hs, 2);
        const std::string s3 = html_section(hs, 3);
        const std::string s4 = html_section(hs, 4);
        const std::string s5 = html_section(hs, 5);
        c.check("H2 SID0 默认 5号/黑/非斜体",
                contains(s0, "font-size:28px;color:black\">English subtitle by : Eduun</span>") &&
                    !contains(s0, "font-style:italic"));
        c.check("H3 SID2 先 18px 红，再 28px 默认黑",
                contains(s2, "font-size:18px;color:red\">red big text</span>") &&
                    contains(s2, "font-size:28px;color:black\"> and normal text</span>"));
        c.check("H4 SID3 缺 font 用 5号、缺 color 用黑色",
                contains(s3, "font-size:28px;color:red\">default size red</span>") &&
                    contains(s3, "font-size:14px;color:black\">default black small</span>") &&
                    contains(s3, "font-size:28px;color:black\">\nplain default line</span>"));
        c.check("H5 SID4 跨行标签：sub/title 两行 18px 红",
                contains(s4, "font-size:18px;color:red\">sub\ntitle</span>") &&
                    contains(s4, "font-size:28px;color:black\"> tag spans lines,\ncontent newlines stay</span>"));
        c.check("H5 SID4 页面不显示标签文本",
                !contains(s4, "&lt;font") && !contains(s4, "&lt;/fc"));
        c.check("H6 SID5 中文与全角标点无乱码",
                contains(s5, "第二块中文字幕，含全角标点：测试。"));
        c.check("H7 sample 全页无原始标签文本",
                !contains(hs, "&lt;font") && !contains(hs, "&lt;/fc"));

        c.check("H8 subtitle HTML 1309 张卡片", count_cards(hb) == 1309);
        c.check("H8 subtitle HTML 页眉（条数/范围/平移/来源）",
                contains(hb, "1309 条字幕") &&
                    contains(hb, "00:00:03,000 → 01:54:06,900") &&
                    contains(hb, "+2.000 s (+2000 ms)") &&
                    contains(hb, "来源 <code>subtitle.srt</code>"));
        const std::string s21 = html_section(hb, 21);
        const std::string s26 = html_section(hb, 26);
        const std::string s1030 = html_section(hb, 1030);
        c.check("H9 SID21 显示时间倒挂红色提示",
                contains(s21, "结束时间不晚于开始时间") && contains(s21, "class=\"warn\""));
        c.check("H10 SID26 未闭合斜体自动闭合到块尾", contains(s26, "font-style:italic"));
        c.check("H11 SID1030 完整斜体正常渲染", contains(s1030, "font-style:italic"));
        c.check("H12 subtitle 全页无原始 i 标签文本",
                !contains(hb, "&lt;i&gt;") && !contains(hb, "&lt;/i&gt;"));
    } else {
        c.check("H0 HTML 文件存在", false,
                std::string("sample=") + (path_exists(sample_html) ? "1" : "0") +
                    " subtitle=" + (path_exists(sub_html) ? "1" : "0"));
    }

    // ------------------------------------------------------------------
    // 5. 边界与失败路径
    // ------------------------------------------------------------------
    std::cout << "\n== 5. 边界与失败路径 ==\n";

    const std::string edge_target = "output/edge/should_not_exist.srt";
    remove_if_exists(edge_target);

    const std::string minus05 = "output/edge/sample_tags_minus0_5.srt";
    remove_if_exists(minus05);
    r = run_program("srttool",
                    {"sample_tags.srt", "--shift", "-0.5", "-o", minus05},
                    "edge_minus0_5.txt");
    c.check("E1 --shift -0.5 退出码 0", r.code == 0, "exit=" + std::to_string(r.code));
    if (path_exists(minus05)) {
        std::vector<Block> b;
        std::string err;
        const bool parsed = parse_srt(ROOT / P(minus05), b, err);
        bool ok = parsed && b.size() == before_sample.size() && !b.empty();
        if (ok) {
            ok = (b[0].begin == 500 && b[0].end == 24500);
        }
        if (ok) {
            for (size_t i = 0; i < b.size(); ++i) {
                if (b[i].begin != before_sample[i].begin - 500 ||
                    b[i].end != before_sample[i].end - 500 ||
                    plain_body(b[i].body) != plain_body(before_sample[i].body)) {
                    ok = false;
                    break;
                }
            }
        }
        c.check("E1 提前 0.5s 生效且正文不变", ok, err);
    } else {
        c.check("E1 输出文件存在", false, "output/edge/sample_tags_minus0_5.srt 不存在");
    }

    r = run_program("srttool",
                    {"sample_tags.srt", "--shift", "-3", "-o", edge_target},
                    "edge_minus3.txt");
    c.check("E2 --shift -3 退出码 1", r.code == 1, "exit=" + std::to_string(r.code));
    c.check("E2 报平移失败且指向 SID 0",
            contains(r.text, "平移失败") && contains(r.text, "SID 0"));
    c.check("E2 不产生半成品输出", !path_exists(edge_target),
            "output/edge/should_not_exist.srt 仍然存在");

    const std::string strip_out = "output/edge/sample_tags_plain.srt";
    remove_if_exists(strip_out);
    r = run_program("srttool",
                    {"sample_tags.srt", "--strip-tags", "-o", strip_out},
                    "edge_strip_tags.txt");
    c.check("E3 --strip-tags 退出码 0", r.code == 0, "exit=" + std::to_string(r.code));
    if (path_exists(strip_out)) {
        const std::string raw = read_text_norm(ROOT / P(strip_out));
        std::vector<Block> blocks;
        std::string err;
        const bool parsed = parse_srt(ROOT / P(strip_out), blocks, err);
        c.check("E3 输出不含 '<' 标签字符", raw.find('<') == std::string::npos);
        bool ok = parsed && blocks.size() == before_sample.size();
        if (ok) {
            for (size_t i = 0; i < blocks.size(); ++i) {
                if (plain_body(blocks[i].body) != plain_body(before_sample[i].body)) {
                    ok = false;
                    break;
                }
            }
        }
        c.check("E3 去标签正文与原 content 一致", ok, err);
    } else {
        c.check("E3 输出文件存在", false, "output/edge/sample_tags_plain.srt 不存在");
    }

    const std::string plus250 = "output/edge/sample_tags_plus250ms.srt";
    remove_if_exists(plus250);
    r = run_program("srttool",
                    {"sample_tags.srt", "--shift-ms", "250", "-o", plus250},
                    "edge_plus250ms.txt");
    c.check("E4 --shift-ms 250 退出码 0", r.code == 0, "exit=" + std::to_string(r.code));
    if (path_exists(plus250)) {
        std::vector<Block> b;
        std::string err;
        const bool parsed = parse_srt(ROOT / P(plus250), b, err);
        bool ok = parsed && b.size() == before_sample.size();
        if (ok) {
            for (size_t i = 0; i < b.size(); ++i) {
                if (b[i].begin != before_sample[i].begin + 250 ||
                    b[i].end != before_sample[i].end + 250) {
                    ok = false;
                    break;
                }
            }
        }
        c.check("E4 每块起止时间 +250ms", ok, err);
        c.check("E4 首块 = 01,250 → 25,250",
                parsed && !b.empty() && b[0].begin == 1250 && b[0].end == 25250);
    } else {
        c.check("E4 输出文件存在", false, "output/edge/sample_tags_plus250ms.srt 不存在");
    }

    const std::string bad_shift_out = "output/edge/bad_shift.srt";
    remove_if_exists(bad_shift_out);
    r = run_program("srttool",
                    {"sample_tags.srt", "--shift", "abc", "-o", bad_shift_out},
                    "edge_bad_shift.txt");
    c.check("E5 --shift abc 退出码 2", r.code == 2, "exit=" + std::to_string(r.code));
    c.check("E5 参数错误信息",
            contains(r.text, "参数错误") && contains(r.text, "合法秒数"));
    c.check("E5 不产生输出文件", !path_exists(bad_shift_out));

    const std::string both_out = "output/edge/both_shifts.srt";
    remove_if_exists(both_out);
    r = run_program("srttool",
                    {"sample_tags.srt", "--shift", "2", "--shift-ms", "1000", "-o", both_out},
                    "edge_both_shifts.txt");
    c.check("E6 --shift 与 --shift-ms 同用退出码 2", r.code == 2,
            "exit=" + std::to_string(r.code));
    c.check("E6 给出互斥错误", contains(r.text, "只能指定一个"));
    c.check("E6 不产生输出文件", !path_exists(both_out));

    r = run_program("srttool", {"sample_tags.srt"}, "edge_no_output.txt");
    c.check("E7 缺 -o/--html 退出码 2", r.code == 2, "exit=" + std::to_string(r.code));
    c.check("E7 提示至少指定输出", contains(r.text, "至少要指定"));

    r = run_program("srttool", {"--help"}, "edge_help.txt");
    c.check("E8 --help 退出码 0", r.code == 0, "exit=" + std::to_string(r.code));
    c.check("E8 打印用法", contains(r.text, "用法:") && contains(r.text, "srttool"));

    const std::string missing_out = "output/edge/missing_input_out.srt";
    remove_if_exists(missing_out);
    r = run_program("srttool",
                    {"no_such.srt", "--shift", "2", "-o", missing_out},
                    "edge_missing_input.txt");
    c.check("E9 输入不存在退出码 1", r.code == 1, "exit=" + std::to_string(r.code));
    c.check("E9 报读取失败", contains(r.text, "读取失败"));
    c.check("E9 不产生输出文件", !path_exists(missing_out));

    const std::string bad_start = "output/edge/bad_start.srt";
    write_text_lf(ROOT / P(bad_start), "00:00:01,000 --> 00:00:05,000\nx\n");
    const std::string bad_start_out = "output/edge/bad_start_out.srt";
    remove_if_exists(bad_start_out);
    r = run_program("srttool",
                    {bad_start, "--shift", "2", "-o", bad_start_out},
                    "edge_bad_structure.txt");
    c.check("E10 结构错误退出码 1", r.code == 1, "exit=" + std::to_string(r.code));
    c.check("E10 报语法错误并给出第 1 行",
            contains(r.text, "语法错误") && contains(r.text, "第 1 行"));
    c.check("E10 不产生输出文件", !path_exists(bad_start_out));

    const std::string unclosed = "output/edge/unclosed_tag.srt";
    write_text_lf(ROOT / P(unclosed), "0\n00:00:01,000 --> 00:00:05,000\n<font=3\n");
    const std::string unclosed_out = "output/edge/unclosed_tag_out.srt";
    remove_if_exists(unclosed_out);
    r = run_program("srttool",
                    {unclosed, "--shift", "2", "-o", unclosed_out},
                    "edge_unclosed_tag.txt");
    c.check("E11 词法错误退出码 1", r.code == 1, "exit=" + std::to_string(r.code));
    c.check("E11 报词法错误并给出第 3 行",
            contains(r.text, "词法错误") && contains(r.text, "第 3 行"));
    c.check("E11 不产生输出文件", !path_exists(unclosed_out));

    const std::string zh_in = "output/edge/中文样例.srt";
    write_text_lf(ROOT / P(zh_in), read_text_norm(ROOT / P("sample_tags.srt")));
    const std::string zh_out = "output/edge/中文输出.srt";
    const std::string zh_html = "output/edge/中文预览.html";
    remove_if_exists(zh_out);
    remove_if_exists(zh_html);
    r = run_program("srttool",
                    {zh_in, "--shift", "2", "--title", "选做样例 · 整体延后 2 秒",
                     "-o", zh_out, "--html", zh_html},
                    "edge_chinese.txt");
    c.check("E12 中文路径/标题退出码 0", r.code == 0, "exit=" + std::to_string(r.code));
    if (path_exists(zh_html) && path_exists(zh_out)) {
        const std::string zh_html_text = read_text_norm(ROOT / P(zh_html));
        std::vector<Block> zh_blocks;
        std::string err;
        const bool parsed = parse_srt(ROOT / P(zh_out), zh_blocks, err);
        c.check("E12 中文标题与来源名无乱码",
                contains(zh_html_text, "<title>选做样例 · 整体延后 2 秒</title>") &&
                    contains(zh_html_text, "<h1>选做样例 · 整体延后 2 秒</h1>") &&
                    contains(zh_html_text, "来源 <code>中文样例.srt</code>") &&
                    !contains(zh_html_text, "\xEF\xBF\xBD"));
        bool ok = parsed && zh_blocks.size() == before_sample.size();
        if (ok) {
            for (size_t i = 0; i < zh_blocks.size(); ++i) {
                if (zh_blocks[i].begin != before_sample[i].begin + 2000 ||
                    zh_blocks[i].end != before_sample[i].end + 2000) {
                    ok = false;
                    break;
                }
            }
        }
        c.check("E12 中文输入内容与 +2s 正常",
                ok && contains(read_text_norm(ROOT / P(zh_out)),
                               "第二块中文字幕，含全角标点：测试。"),
                err);
    } else {
        c.check("E12 中文输出文件存在", false,
                std::string("srt=") + (path_exists(zh_out) ? "1" : "0") +
                    " html=" + (path_exists(zh_html) ? "1" : "0"));
    }

    const std::string empty_in = "output/edge/empty.srt";
    write_text_lf(ROOT / P(empty_in), std::string());
    const std::string empty_out = "output/edge/empty_out.srt";
    const std::string empty_html = "output/edge/empty_out.html";
    remove_if_exists(empty_out);
    remove_if_exists(empty_html);
    r = run_program("srttool",
                    {empty_in, "--shift", "2", "-o", empty_out, "--html", empty_html},
                    "edge_empty.txt");
    c.check("E13 空输入退出码 0", r.code == 0, "exit=" + std::to_string(r.code));
    c.check("E13 空输入产 0 条字幕", contains(r.text, "解析: 0 条字幕, 0 条语义警告"));
    if (path_exists(empty_out) && path_exists(empty_html)) {
        const std::string empty_html_text = read_text_norm(ROOT / P(empty_html));
        std::error_code size_ec;
        const auto sz = fs::file_size(ROOT / P(empty_out), size_ec);
        c.check("E13 空 SRT 为 0 字节", !size_ec && sz == 0);
        c.check("E13 空 HTML 合法且 0 张卡片",
                count_cards(empty_html_text) == 0 && contains(empty_html_text, "0 条字幕"));
    } else {
        c.check("E13 空输入输出文件存在", false,
                std::string("srt=") + (path_exists(empty_out) ? "1" : "0") +
                    " html=" + (path_exists(empty_html) ? "1" : "0"));
    }

    // ------------------------------------------------------------------
    // 6. 汇总
    // ------------------------------------------------------------------
    write_summary(c, generated_at);
    write_text_report(c, generated_at);

    std::cout << "\n== 汇总 ==\n";
    std::cout << "检查项: " << c.rows.size() << "  通过: " << c.passed()
              << "  失败: " << c.failed << "\n";
    std::cout << "摘要: output/member4_test_summary.json\n";
    std::cout << "结果: " << (c.failed == 0 ? "PASS" : "FAIL") << "\n";
    return c.failed == 0 ? 0 : 1;
}
