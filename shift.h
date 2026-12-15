// ============================================================
// shift.h —— 3号 时间平移 / SRT 写回 / HTML 样式预览 接口
// 数据流（与 1、2 号已定契约一致）:
//   read_file_lines -> lex -> parse -> shift_subtitles
//   -> build_srt（写回 .srt） / build_html（样式预览）
// 依赖: 只依赖 common.h 的 Time / Subt / StyleRun，不改 1、2 号任何契约。
// ============================================================
#ifndef SRT_SHIFT_H
#define SRT_SHIFT_H

#include <string>
#include <vector>

#include "common.h"

// 平移/导出阶段的可预期错误（不是语法/词法错误）
// sid: 出错字幕的序号；与具体字幕无关的校验错误填 -1
struct ShiftError {
    int         sid;
    std::string msg;
};

// 平移后时间范围上限：9999:59:59,999（保证格式化后小时不超过 4 位）
constexpr long long SRT_MAX_MS = (9999LL * 3600 + 59 * 60 + 59) * 1000 + 999;

// 平移步长（秒，字符串，可带 +/- 与小数，如 "2"、"-1.5"、"+0.25"）-> 毫秒
// 规则: 四舍五入到毫秒；非法格式 / 超出 ±SRT_MAX_MS 返回 false（out_ms 不变）
bool parse_shift_seconds(const std::string& text, long long& out_ms);

// 返回平移后的新字幕数组；原数组只读。
// delta_ms > 0 整体延后，< 0 整体提前（如 2 秒 = +2000）。
// 只改 begin / end，sid、content、runs、raw 一律不动。
// 失败（任一结果 < 0、> SRT_MAX_MS、或原时间字段越界）抛 ShiftError，原数组不受影响。
std::vector<Subt> shift_subtitles(const std::vector<Subt>& subs, long long delta_ms);

// 原地版：先全部校验并算好，再统一写回（强异常安全：抛异常时 subs 不变）
void shift_subtitles_inplace(std::vector<Subt>& subs, long long delta_ms);

// Time -> "hh:mm:ss,mmm"（小时不足两位补 0，超过 99 时按实际位数输出）
std::string format_srt_time(const Time& t);

// 导出 SRT 文本（UTF-8，LF 换行；块间空一行，末尾一个 '\n'）
// strip_tags = false（默认）: 写 Subt::raw，保留并规范化样式标签（适合选做样例/无损写回）
// strip_tags = true         : 写 Subt::content，去标签纯文本（适合只要文本的场景）
// SID 依次使用 Subt::sid（不重排）；空正文会保留空内容行。
std::string build_srt(const std::vector<Subt>& subs, bool strip_tags = false);

// 生成独立 HTML 样式预览（单文件、内联 CSS、无外部依赖、无 JS）
// 遍历 Subt::runs 渲染：font_size -> 像素字号，color -> CSS 颜色，italic -> 斜体；
// 空格与换行用 white-space: pre-wrap 原样保留；所有文本做 HTML 转义。
// title: 页面标题；delta_ms: 本页字幕相对原文件已平移的毫秒数（仅页眉展示用，可传 0）；
// source_name: 来源文件名（仅页眉展示用，可为空）。
std::string build_html(const std::vector<Subt>& subs, const std::string& title,
                       long long delta_ms = 0, const std::string& source_name = "");

#endif // SRT_SHIFT_H
