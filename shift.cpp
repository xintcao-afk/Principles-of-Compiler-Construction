// ============================================================
// shift.cpp —— 3号 实现：时间平移 / SRT 写回 / HTML 样式预览
// 编译: 与 lexer.cpp、parser.cpp、main.cpp 一起编译时加 -DLEXER_NO_MAIN
// 设计约定见 docs/member3.md
// ============================================================
#include "shift.h"

#include <cctype>
#include <cstdio>
#include <string>
#include <utility>
#include <vector>

namespace {

bool is_digit(char c) {
    return c >= '0' && c <= '9';
}

bool is_hex(char c) {
    return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
}

// 与 2 号 parser.cpp 的校验规则保持同口径（防御性复查：手工构造的 Subt 也不让非法值进 HTML）
bool valid_css_color(const std::string& v) {
    if (v.empty()) return false;
    if (v[0] == '#') {
        if (v.size() != 4 && v.size() != 7) return false;
        for (size_t i = 1; i < v.size(); ++i) {
            if (!is_hex(v[i])) return false;
        }
        return true;
    }
    for (char c : v) {
        unsigned char u = static_cast<unsigned char>(c);
        if (!(std::isalpha(u) || std::isdigit(u) || c == '-' || c == '_')) return false;
    }
    return true;
}

// 字号(1..7) -> 预览像素；默认 5 号 -> 28px。超出范围封顶，保证样式合法
int css_font_px(int font_size) {
    switch (font_size) {
        case 1: return 12;
        case 2: return 14;
        case 3: return 18;
        case 4: return 22;
        case 5: return 28;
        case 6: return 36;
        case 7: return 48;
        default: return font_size <= 0 ? 12 : 64;
    }
}

std::string escape_html(const std::string& s) {
    std::string out;
    out.reserve(s.size() + 16);
    for (char c : s) {
        switch (c) {
            case '&':  out += "&amp;"; break;
            case '<':  out += "&lt;"; break;
            case '>':  out += "&gt;"; break;
            case '"':  out += "&quot;"; break;
            case '\'': out += "&#39;"; break;
            default:   out += c; break;
        }
    }
    return out;
}

std::string format_delta(long long delta_ms) {
    if (delta_ms == 0) return "未平移";

    char buf[64];
    long long abs_ms = delta_ms < 0 ? -delta_ms : delta_ms;
    std::snprintf(buf, sizeof(buf), "%s%lld.%03lld s (%s%lld ms)",
                  delta_ms > 0 ? "+" : "-",
                  abs_ms / 1000, abs_ms % 1000,
                  delta_ms > 0 ? "+" : "-", abs_ms);
    return std::string(buf);
}

// 取正文用于写回：raw 优先（含规范化标签），空则 content，再空则由 runs 拼
std::string body_for_srt(const Subt& s, bool strip_tags) {
    if (strip_tags) return s.content;
    if (!s.raw.empty()) return s.raw;
    if (!s.content.empty()) return s.content;
    std::string joined;
    for (const StyleRun& r : s.runs) joined += r.text;
    return joined;
}

} // namespace

// ---------- 秒 -> 毫秒（精确到毫秒，四舍五入） ----------
bool parse_shift_seconds(const std::string& text, long long& out_ms) {
    const size_t n = text.size();
    if (n == 0) return false;

    size_t i = 0;
    bool neg = false;
    if (text[i] == '+' || text[i] == '-') {
        neg = (text[i] == '-');
        ++i;
    }

    // 整数部分：至少一位数字
    size_t int_begin = i;
    long long int_part = 0;
    const long long kIntLimit = 1000000000LL; // 防溢出；之后还会按 SRT_MAX_MS 再校验
    while (i < n && is_digit(text[i])) {
        int_part = int_part * 10 + (text[i] - '0');
        if (int_part > kIntLimit) return false;
        ++i;
        (void)int_begin;
    }
    if (i == int_begin) return false;

    // 小数部分：可选，最多取 4 位（第 4 位用于四舍五入到毫秒）
    long long frac_ms = 0;
    if (i < n && text[i] == '.') {
        ++i;
        size_t frac_begin = i;
        int pos = 0;
        int digits[4] = {0, 0, 0, 0};
        while (i < n && is_digit(text[i])) {
            if (pos < 4) digits[pos] = text[i] - '0';
            ++pos;
            ++i;
        }
        if (i == frac_begin) return false; // "1." 非法
        frac_ms = digits[0] * 100 + digits[1] * 10 + digits[2];
        if (digits[3] >= 5) ++frac_ms;
    }

    if (i != n) return false; // 尾随非法字符

    long long total_ms = int_part * 1000 + frac_ms; // frac_ms 进位由加法自然处理
    if (total_ms < 0 || total_ms > SRT_MAX_MS) return false;

    out_ms = neg ? -total_ms : total_ms;
    return true;
}

// ---------- 时间平移 ----------
void shift_subtitles_inplace(std::vector<Subt>& subs, long long delta_ms) {
    if (delta_ms > SRT_MAX_MS || delta_ms < -SRT_MAX_MS) {
        throw ShiftError{-1, "平移步长超出支持范围(±9999:59:59,999)"};
    }

    // 第一遍：全部校验并算好新时间，不修改 subs（强异常安全）
    std::vector<std::pair<long long, long long>> shifted(subs.size());
    for (size_t i = 0; i < subs.size(); ++i) {
        const Subt& s = subs[i];
        if (!s.begin.valid() || !s.end.valid()) {
            throw ShiftError{s.sid, "原时间字段越界，无法平移: " + format_srt_time(s.begin) +
                                       " --> " + format_srt_time(s.end)};
        }
        long long b = s.begin.to_ms() + delta_ms;
        long long e = s.end.to_ms() + delta_ms;
        if (b < 0 || e < 0) {
            throw ShiftError{s.sid, std::string("平移后时间早于 00:00:00,000（") +
                                       (delta_ms < 0 ? "提前量过大" : "时间异常") + "）"};
        }
        if (b > SRT_MAX_MS || e > SRT_MAX_MS) {
            throw ShiftError{s.sid, "平移后时间超出 9999:59:59,999"};
        }
        shifted[i] = {b, e};
    }

    // 第二遍：统一写回，只动 begin / end
    for (size_t i = 0; i < subs.size(); ++i) {
        subs[i].begin = Time::from_ms(shifted[i].first);
        subs[i].end   = Time::from_ms(shifted[i].second);
    }
}

std::vector<Subt> shift_subtitles(const std::vector<Subt>& subs, long long delta_ms) {
    std::vector<Subt> out = subs; // 拷贝；失败时调用方仍持有原数组
    shift_subtitles_inplace(out, delta_ms);
    return out;
}

// ---------- SRT 格式化 ----------
std::string format_srt_time(const Time& t) {
    char buf[40];
    std::snprintf(buf, sizeof(buf), "%02d:%02d:%02d,%03d",
                  t.hour, t.minute, t.second, t.msecond);
    return std::string(buf);
}

std::string build_srt(const std::vector<Subt>& subs, bool strip_tags) {
    std::string out;
    out.reserve(subs.size() * 96 + 64);
    for (size_t i = 0; i < subs.size(); ++i) {
        const Subt& s = subs[i];
        if (i > 0) out += '\n'; // 上一块已以 '\n' 结束 -> 块间空一行
        out += std::to_string(s.sid);
        out += '\n';
        out += format_srt_time(s.begin);
        out += " --> ";
        out += format_srt_time(s.end);
        out += '\n';
        out += body_for_srt(s, strip_tags);
        out += '\n';
    }
    return out;
}

// ---------- HTML 样式预览 ----------
std::string build_html(const std::vector<Subt>& subs, const std::string& title,
                       long long delta_ms, const std::string& source_name) {
    const std::string page_title = title.empty() ? "SRT 字幕样式预览" : title;
    std::string h;
    h.reserve(subs.size() * 420 + 4096);

    h += "<!DOCTYPE html>\n<html lang=\"zh-CN\">\n<head>\n";
    h += "<meta charset=\"utf-8\">\n";
    h += "<meta name=\"viewport\" content=\"width=device-width, initial-scale=1\">\n";
    h += "<title>" + escape_html(page_title) + "</title>\n";
    h += "<style>\n";
    h += ":root{--bg:#eef1f5;--card:#fff;--ink:#1a2230;--muted:#667085;--line:#dfe5ee;"
         "--accent:#2563eb;--screen:#f7f8fa}\n";
    h += "*{box-sizing:border-box}\n";
    h += "html,body{margin:0;padding:0}\n";
    h += "body{background:var(--bg);color:var(--ink);line-height:1.6;"
         "font-family:\"Segoe UI\",\"Microsoft YaHei\",system-ui,-apple-system,"
         "\"PingFang SC\",\"Noto Sans CJK SC\",sans-serif}\n";
    h += ".hero{max-width:980px;margin:0 auto;padding:40px 24px 10px}\n";
    h += ".eyebrow{font-size:12px;letter-spacing:.18em;color:var(--accent);font-weight:700}\n";
    h += "h1{margin:8px 0 6px;font-size:28px;line-height:1.25;overflow-wrap:anywhere}\n";
    h += ".meta{margin:0;color:var(--muted);font-size:14px}\n";
    h += ".meta code{font-family:Consolas,\"SFMono-Regular\",monospace;font-size:13px;"
         "background:#e6ebf3;border-radius:4px;padding:1px 5px}\n";
    h += ".legend{max-width:980px;margin:10px auto 0;padding:0 24px;color:var(--muted);font-size:13px}\n";
    h += "main{max-width:980px;margin:0 auto;padding:10px 24px 56px}\n";
    h += ".subs{list-style:none;margin:0;padding:0}\n";
    h += ".sub{background:var(--card);border:1px solid var(--line);border-radius:14px;"
         "padding:14px 16px 16px;margin:14px 0;box-shadow:0 1px 2px rgba(16,24,40,.04)}\n";
    h += ".sub-head{display:flex;flex-wrap:wrap;align-items:baseline;gap:10px;"
         "font-size:13px;color:var(--muted);margin-bottom:10px}\n";
    h += ".sid{font-weight:700;color:var(--accent);font-family:Consolas,\"SFMono-Regular\",monospace}\n";
    h += ".time{font-family:Consolas,\"SFMono-Regular\",monospace;color:#334155}\n";
    h += ".dur{margin-left:auto;font-family:Consolas,\"SFMono-Regular\",monospace;color:#475467}\n";
    h += ".dur.bad{color:#b42318;font-weight:700}\n";
    h += ".warn{color:#b42318;background:#fee4e2;border-radius:999px;padding:1px 8px;font-size:12px}\n";
    h += ".screen{background:var(--screen);border:1px solid #e6eaf0;border-radius:10px;"
         "padding:22px 24px;display:flex;align-items:center;justify-content:center;min-height:86px}\n";
    h += ".caption{width:100%;text-align:center;white-space:pre-wrap;overflow-wrap:anywhere;"
         "word-break:break-word;line-height:1.45}\n";
    h += ".empty{color:#98a2b3;font-size:14px}\n";
    h += "footer{max-width:980px;margin:0 auto;padding:0 24px 40px;color:var(--muted);font-size:12px}\n";
    h += "@media(max-width:600px){.hero{padding:28px 16px 8px}.legend{padding:0 16px}"
         "main{padding:10px 14px 40px}h1{font-size:22px}.screen{padding:16px 14px}}\n";
    h += "@media print{body{background:#fff}.sub{break-inside:avoid;box-shadow:none}}\n";
    h += "</style>\n</head>\n<body>\n";

    // ---- 页眉 ----
    h += "<header class=\"hero\">\n";
    h += "  <div class=\"eyebrow\">SRT SUBTITLE PREVIEW</div>\n";
    h += "  <h1>" + escape_html(page_title) + "</h1>\n";
    h += "  <p class=\"meta\">" + std::to_string(subs.size()) + " 条字幕";
    if (!subs.empty()) {
        h += " · 时间范围 <code>" + format_srt_time(subs.front().begin) +
             " → " + format_srt_time(subs.back().end) + "</code>";
    }
    h += " · 平移 <code>" + escape_html(format_delta(delta_ms)) + "</code>";
    if (!source_name.empty()) {
        h += " · 来源 <code>" + escape_html(source_name) + "</code>";
    }
    h += "</p>\n</header>\n";

    h += "<p class=\"legend\">样式预览按解析结果逐段渲染：默认 5 号字、黑色、非斜体；"
         "字号 1–7 对应 12 / 14 / 18 / 22 / 28 / 36 / 48 px；"
         "颜色直接取标签值（仅允许颜色名或 #rgb / #rrggbb）；空格与换行原样保留。"
         "预览底色为浅色，保证默认黑色文字可见。</p>\n";

    // ---- 字幕卡片 ----
    h += "<main>\n<ol class=\"subs\">\n";
    for (size_t i = 0; i < subs.size(); ++i) {
        const Subt& s = subs[i];
        long long dur_ms = s.end.to_ms() - s.begin.to_ms();
        char dur_buf[48];
        std::snprintf(dur_buf, sizeof(dur_buf), "%.3f s", static_cast<double>(dur_ms) / 1000.0);

        h += "<li class=\"sub\" id=\"sub-" + std::to_string(s.sid) + "\">\n";
        h += "  <div class=\"sub-head\">";
        h += "<span class=\"sid\">#" + std::to_string(s.sid) + "</span>";
        h += "<span class=\"time\">" + format_srt_time(s.begin) + " → " +
             format_srt_time(s.end) + "</span>";
        if (dur_ms <= 0) {
            h += "<span class=\"warn\">结束时间不晚于开始时间</span>";
        }
        h += "<span class=\"dur" + std::string(dur_ms <= 0 ? " bad" : "") + "\">" +
             std::string(dur_buf) + "</span>";
        h += "</div>\n";

        h += "  <div class=\"screen\"><div class=\"caption\">";
        if (s.runs.empty()) {
            if (!s.content.empty()) {
                // 兼容手工构造的 Subt（没填 runs 只有 content）
                h += "<span style=\"font-size:28px;color:black\">" +
                     escape_html(s.content) + "</span>";
            } else {
                h += "<span class=\"empty\">（空字幕）</span>";
            }
        } else {
            bool any = false;
            for (const StyleRun& r : s.runs) {
                if (r.text.empty()) continue;
                any = true;
                const std::string color = valid_css_color(r.color) ? r.color : "black";
                h += "<span style=\"font-size:" + std::to_string(css_font_px(r.font_size)) +
                     "px;color:" + escape_html(color) +
                     (r.italic ? ";font-style:italic" : "") + "\">" +
                     escape_html(r.text) + "</span>";
            }
            if (!any) h += "<span class=\"empty\">（空字幕）</span>";
        }
        h += "</div></div>\n";
        h += "</li>\n";
    }
    h += "</ol>\n</main>\n";
    h += "<footer>由 srt 字幕解释器（3号：时间平移与样式预览）生成 · "
         "字号为预览映射值，非播放器实际渲染</footer>\n";
    h += "</body>\n</html>\n";
    return h;
}
