#include "accelerator/accelerator_text.h"
#include "accelerator/accelerator_types.h"

#include <cctype>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace claw4::accelerator {
namespace {

void ReplaceAll(std::string& s, std::string_view from, std::string_view to) {
  if (from.empty()) return;
  std::size_t pos = 0;
  while ((pos = s.find(from, pos)) != std::string::npos) {
    s.replace(pos, from.size(), to);
    pos += to.size();
  }
}

bool ReadBraceGroup(std::string_view src, std::size_t open_pos,
                    std::string& content, std::size_t& after_close) {
  if (open_pos >= src.size() || src[open_pos] != '{') return false;
  int depth = 0;
  for (std::size_t i = open_pos; i < src.size(); ++i) {
    if (src[i] == '\\' && i + 1 < src.size()) {
      ++i;
      continue;
    }
    if (src[i] == '{') {
      ++depth;
    } else if (src[i] == '}') {
      --depth;
      if (depth == 0) {
        content.assign(src.substr(open_pos + 1, i - open_pos - 1));
        after_close = i + 1;
        return true;
      }
    }
  }
  return false;
}

bool NeedsParensForFraction(std::string_view expr) {
  int depth = 0;
  for (std::size_t i = 0; i < expr.size(); ++i) {
    const char c = expr[i];
    if (c == '(') ++depth;
    else if (c == ')') --depth;
    else if (depth == 0 && (c == '+' || (c == '-' && i > 0) || c == ' ')) {
      return true;
    }
  }
  return false;
}

// Note: Noto Sans Common 20px cbin covers ASCII digits, operators, parentheses,
// common punctuation and CJK/Greek/math symbols; keep superscripts/subscripts in
// universally supported ASCII/common notation (^2, _1) or simple symbols so LVGL
// never renders missing-glyph boxes on device.
bool ConvertLatexMath(std::string_view raw, std::string& out) {
  std::string s(raw);
  // Trim leading/trailing spaces
  while (!s.empty() && std::isspace(static_cast<unsigned char>(s.front()))) s.erase(s.begin());
  while (!s.empty() && std::isspace(static_cast<unsigned char>(s.back()))) s.pop_back();
  if (s.empty()) {
    out.clear();
    return true;
  }

  // Reject multi-line environments / matrices / cases / integrals / limits that
  // cannot be faithfully shown as a single readable linear formula on device.
  static const char* const kUnsupportedTokens[] = {
      "\\begin", "\\end", "\\matrix", "\\pmatrix", "\\bmatrix", "\\cases",
      "\\int", "\\oint", "\\sum_", "\\prod_", "\\lim_", "\\binom",
      "\\overset", "\\underset", "\\substack", "\\xleftarrow", "\\xrightarrow",
  };
  for (const char* tok : kUnsupportedTokens) {
    if (s.find(tok) != std::string::npos) return false;
  }

  // Strip benign sizing and spacing macros first.
  static const std::pair<std::string_view, std::string_view> kCleanup[] = {
      {"\\left", ""},
      {"\\right", ""},
      {"\\,", " "},
      {"\\;", " "},
      {"\\:", " "},
      {"\\!", ""},
      {"\\quad", "  "},
      {"\\qquad", "   "},
      {"\\displaystyle", ""},
      {"\\textstyle", ""},
  };
  for (const auto& [k, v] : kCleanup) ReplaceAll(s, k, v);

  // Iteratively expand structured macros: \frac{a}{b}, \dfrac{a}{b}, \sqrt{x},
  // \sqrt[n]{x}, \text{...}, \mathrm{...}, \mathbf{...}, \overline{...}, \vec{...}
  for (int pass = 0; pass < 12; ++pass) {
    bool changed = false;
    for (const std::string_view frac_cmd : {"\\dfrac", "\\tfrac", "\\frac"}) {
      const auto pos = s.find(frac_cmd);
      if (pos != std::string::npos) {
        std::size_t p = pos + frac_cmd.size();
        while (p < s.size() && s[p] == ' ') ++p;
        std::string num, den;
        std::size_t after_num = 0, after_den = 0;
        if (!ReadBraceGroup(s, p, num, after_num)) return false;
        while (after_num < s.size() && s[after_num] == ' ') ++after_num;
        if (!ReadBraceGroup(s, after_num, den, after_den)) return false;
        std::string conv_num, conv_den;
        if (!ConvertLatexMath(num, conv_num) || !ConvertLatexMath(den, conv_den)) {
          return false;
        }
        const std::string lhs = NeedsParensForFraction(conv_num) ? "(" + conv_num + ")" : conv_num;
        const std::string rhs = NeedsParensForFraction(conv_den) || conv_den.find('/') != std::string::npos
                                    ? "(" + conv_den + ")"
                                    : conv_den;
        s.replace(pos, after_den - pos, lhs + "/" + rhs);
        changed = true;
        break;
      }
    }
    if (changed) continue;

    const auto sqrt_pos = s.find("\\sqrt");
    if (sqrt_pos != std::string::npos) {
      std::size_t p = sqrt_pos + 5;
      std::string degree;
      if (p < s.size() && s[p] == '[') {
        const auto close_b = s.find(']', p + 1);
        if (close_b == std::string::npos) return false;
        if (!ConvertLatexMath(std::string_view(s).substr(p + 1, close_b - p - 1), degree)) {
          return false;
        }
        p = close_b + 1;
      }
      std::string radicand;
      std::size_t after_rad = 0;
      if (!ReadBraceGroup(s, p, radicand, after_rad)) return false;
      std::string conv_rad;
      if (!ConvertLatexMath(radicand, conv_rad)) return false;
      const std::string prefix = degree.empty() ? "√" : "(" + degree + "√)";
      const bool simple = conv_rad.size() <= 2 &&
                          conv_rad.find_first_of("+-*/^ ") == std::string::npos;
      const std::string rep = degree.empty()
                                  ? (simple ? "√" + conv_rad : "√(" + conv_rad + ")")
                                  : degree + "次√(" + conv_rad + ")";
      s.replace(sqrt_pos, after_rad - sqrt_pos, rep);
      continue;
    }

    bool wrapper_replaced = false;
    for (const std::string_view wrap_cmd :
         {"\\text", "\\mathrm", "\\mathbf", "\\mathit", "\\overline", "\\underline"}) {
      const auto pos = s.find(wrap_cmd);
      if (pos != std::string::npos) {
        std::size_t p = pos + wrap_cmd.size();
        while (p < s.size() && s[p] == ' ') ++p;
        std::string inner;
        std::size_t after_inner = 0;
        if (!ReadBraceGroup(s, p, inner, after_inner)) return false;
        std::string conv_inner;
        if (wrap_cmd == "\\text") {
          conv_inner = inner;
        } else if (!ConvertLatexMath(inner, conv_inner)) {
          return false;
        }
        s.replace(pos, after_inner - pos, conv_inner);
        wrapper_replaced = true;
        break;
      }
    }
    if (wrapper_replaced) continue;
    break;
  }

  // Known middle-school symbol macros (ordered longest-first where prefixes overlap).
  static const std::pair<std::string_view, std::string_view> kSymbols[] = {
      {"\\Leftrightarrow", "<=>"},
      {"\\Rightarrow", "=>"},
      {"\\leftrightarrow", "<->"},
      {"\\rightarrow", "->"},
      {"\\leftarrow", "<-"},
      {"\\triangle", "△"},
      {"\\parallel", "∥"},
      {"\\perp", "⊥"},
      {"\\angle", "∠"},
      {"\\approx", "≈"},
      {"\\equiv", "≡"},
      {"\\neq", "≠"},
      {"\\ne", "≠"},
      {"\\leq", "≤"},
      {"\\le", "≤"},
      {"\\geq", "≥"},
      {"\\ge", "≥"},
      {"\\times", "×"},
      {"\\cdot", "·"},
      {"\\div", "÷"},
      {"\\pm", "±"},
      {"\\mp", "∓"},
      {"\\infty", "∞"},
      {"^{\\circ}", "°"},
      {"^\\circ", "°"},
      {"\\circ", "°"},
      {"\\alpha", "α"},
      {"\\beta", "β"},
      {"\\gamma", "γ"},
      {"\\theta", "θ"},
      {"\\Delta", "△"},
      {"\\pi", "π"},
      {"\\rho", "ρ"},
      {"\\Omega", "Ω"},
      {"\\in", "∈"},
      {"\\cup", "∪"},
      {"\\cap", "∩"},
      {"\\subset", "包含于"},
      {"\\because", "∵"},
      {"\\therefore", "∴"},
      {"\\dots", "..."},
      {"\\cdots", "..."},
      {"\\%", "%"},
      {"\\{", "{"},
      {"\\}", "}"},
      {"\\|", "|"},
      {"\\lvert", "|"},
      {"\\rvert", "|"},
  };
  for (const auto& [macro, sym] : kSymbols) {
    // Ensure macro boundary when macro ends with ASCII letters.
    std::size_t pos = 0;
    const bool alpha_macro = !macro.empty() &&
                             std::isalpha(static_cast<unsigned char>(macro.back()));
    while ((pos = s.find(macro, pos)) != std::string::npos) {
      const std::size_t after = pos + macro.size();
      if (alpha_macro && after < s.size() &&
          std::isalpha(static_cast<unsigned char>(s[after]))) {
        pos = after;
        continue;
      }
      std::size_t consume = macro.size();
      if (alpha_macro && after < s.size() && s[after] == ' ' &&
          !sym.empty() && static_cast<unsigned char>(sym[0]) >= 0x80) {
        // Consume single separator space after a LaTeX control word.
        ++consume;
      }
      s.replace(pos, consume, sym);
      pos += sym.size();
    }
  }

  // Standard trig/log functions: strip leading backslash.
  for (const std::string_view fn : {"\\sin", "\\cos", "\\tan", "\\log", "\\ln", "\\max", "\\min"}) {
    std::size_t pos = 0;
    while ((pos = s.find(fn, pos)) != std::string::npos) {
      const std::size_t after = pos + fn.size();
      if (after < s.size() && std::isalpha(static_cast<unsigned char>(s[after]))) {
        pos = after;
        continue;
      }
      s.erase(pos, 1);  // remove '\'
      pos += fn.size() - 1;
    }
  }

  // Simplify ^{...} and _{...}
  for (const char op : {'^', '_'}) {
    std::size_t pos = 0;
    while ((pos = s.find(op, pos)) != std::string::npos) {
      if (pos + 1 < s.size() && s[pos + 1] == '{') {
        std::string grp;
        std::size_t after_grp = 0;
        if (!ReadBraceGroup(s, pos + 1, grp, after_grp)) return false;
        std::string conv_grp;
        if (!ConvertLatexMath(grp, conv_grp)) return false;
        if (op == '^' && conv_grp == "°") {
          s.replace(pos, after_grp - pos, "°");
          pos += std::string("°").size();
          continue;
        }
        const bool simple = conv_grp.size() == 1 ||
                            conv_grp.find_first_not_of(
                                "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789") ==
                                std::string::npos;
        const std::string rep =
            std::string(1, op) + (simple ? conv_grp : "(" + conv_grp + ")");
        s.replace(pos, after_grp - pos, rep);
        pos += rep.size();
      } else {
        ++pos;
      }
    }
  }

  // Unwrap remaining plain grouping braces {x} -> x when no backslash remains.
  if (s.find('\\') != std::string::npos) {
    // Unknown LaTeX command remained! Refuse to render incomplete formula.
    return false;
  }
  std::string unwrapped;
  unwrapped.reserve(s.size());
  int brace_depth = 0;
  for (char c : s) {
    if (c == '{') {
      ++brace_depth;
    } else if (c == '}') {
      if (brace_depth == 0) return false;
      --brace_depth;
    } else {
      unwrapped.push_back(c);
    }
  }
  if (brace_depth != 0) return false;
  out = std::move(unwrapped);
  return true;
}

std::string StripMarkdownLine(std::string_view line) {
  std::string s(line);
  std::size_t lead = 0;
  while (lead < s.size() && (s[lead] == ' ' || s[lead] == '\t')) ++lead;
  if (s.compare(lead, 4, "### ") == 0) {
    s.erase(lead, 4);
  } else if (s.compare(lead, 2, "> ") == 0) {
    s.replace(lead, 2, "｜");
  }

  // Strip **bold** markers when balanced
  std::string no_bold;
  no_bold.reserve(s.size());
  for (std::size_t i = 0; i < s.size();) {
    if (i + 1 < s.size() && s[i] == '*' && s[i + 1] == '*') {
      const auto end = s.find("**", i + 2);
      if (end != std::string::npos && end > i + 2) {
        no_bold.append(s, i + 2, end - (i + 2));
        i = end + 2;
        continue;
      }
    }
    no_bold.push_back(s[i++]);
  }

  // Strip single *italic* markers when balanced and non-whitespace bounded
  std::string clean;
  clean.reserve(no_bold.size());
  for (std::size_t i = 0; i < no_bold.size();) {
    if (no_bold[i] == '*' && i + 1 < no_bold.size() && no_bold[i + 1] != ' ') {
      const auto end = no_bold.find('*', i + 1);
      if (end != std::string::npos && end > i + 1 && no_bold[end - 1] != ' ') {
        clean.append(no_bold, i + 1, end - (i + 1));
        i = end + 1;
        continue;
      }
    }
    clean.push_back(no_bold[i++]);
  }
  return clean;
}

}  // namespace

FormattedText FormatAcceleratorText(std::string_view input) {
  FormattedText result;
  if (input.empty()) return result;

  // Normalize CRLF -> LF first.
  std::string norm;
  norm.reserve(input.size());
  for (std::size_t i = 0; i < input.size(); ++i) {
    if (input[i] == '\r') {
      if (i + 1 < input.size() && input[i + 1] == '\n') continue;
      norm.push_back('\n');
    } else {
      norm.push_back(input[i]);
    }
  }

  // Tokenize $$...$$ and $...$ math segments before stripping markdown `*` so
  // multiplication `a * b` inside `$...$` is never treated as italic markup.
  std::string math_expanded;
  math_expanded.reserve(norm.size());
  for (std::size_t i = 0; i < norm.size();) {
    if (i + 1 < norm.size() && norm[i] == '$' && norm[i + 1] == '$') {
      const auto close = norm.find("$$", i + 2);
      if (close == std::string::npos) {
        result.has_math = true;
        result.unsupported_formula = true;
        math_expanded.append(norm, i, norm.size() - i);
        break;
      }
      result.has_math = true;
      std::string converted;
      if (!ConvertLatexMath(std::string_view(norm).substr(i + 2, close - (i + 2)),
                            converted)) {
        result.unsupported_formula = true;
      }
      if (!math_expanded.empty() && math_expanded.back() != '\n') math_expanded.push_back('\n');
      math_expanded.append(converted.empty() ? "[复杂公式]" : converted);
      i = close + 2;
      if (i < norm.size() && norm[i] != '\n') math_expanded.push_back('\n');
      continue;
    }
    if (norm[i] == '$') {
      const auto line_end = norm.find('\n', i + 1);
      const auto close = norm.find('$', i + 1);
      if (close != std::string::npos && (line_end == std::string::npos || close < line_end) &&
          close > i + 1) {
        result.has_math = true;
        std::string converted;
        if (!ConvertLatexMath(std::string_view(norm).substr(i + 1, close - (i + 1)),
                              converted)) {
          result.unsupported_formula = true;
        }
        math_expanded.append(converted.empty() ? "[复杂公式]" : converted);
        i = close + 1;
        continue;
      }
    }
    // Also detect un-delimited raw LaTeX macros such as \frac{...}{...}
    if (norm[i] == '\\' && i + 1 < norm.size() &&
        std::isalpha(static_cast<unsigned char>(norm[i + 1]))) {
      result.has_math = true;
      result.unsupported_formula = true;
    }
    math_expanded.push_back(norm[i++]);
  }

  // Apply per-line Markdown cleanup while preserving intentional line breaks.
  std::string final_text;
  final_text.reserve(math_expanded.size());
  std::size_t start = 0;
  while (start <= math_expanded.size()) {
    const auto nl = math_expanded.find('\n', start);
    const std::string_view line =
        nl == std::string::npos
            ? std::string_view(math_expanded).substr(start)
            : std::string_view(math_expanded).substr(start, nl - start);
    if (start > 0) final_text.push_back('\n');
    final_text.append(StripMarkdownLine(line));
    if (nl == std::string::npos) break;
    start = nl + 1;
  }

  result.text = std::move(final_text);
  return result;
}

const char* RatingWireName(CardRating rating) {
  switch (rating) {
    case CardRating::Again:
      return "again";
    case CardRating::Hard:
      return "hard";
    case CardRating::Good:
      return "good";
    case CardRating::Easy:
      return "easy";
  }
  return "good";
}

const char* MathModeWireName(MathCheckinMode mode) {
  switch (mode) {
    case MathCheckinMode::Normal:
      return "normal";
    case MathCheckinMode::Hard:
      return "hard";
    case MathCheckinMode::None:
      break;
  }
  return "";
}

std::string FormatGradeSemesterLabel(const std::string& grade,
                                     const std::string& semester_key) {
  std::string out;
  if (grade == "grade7") out = "七年级";
  else if (grade == "grade8") out = "八年级";
  else if (grade == "grade9") out = "九年级";
  else out = grade;

  if (semester_key.size() >= 2 &&
      semester_key.compare(semester_key.size() - 2, 2, "-1") == 0) {
    out += "上册";
  } else if (semester_key.size() >= 2 &&
             semester_key.compare(semester_key.size() - 2, 2, "-2") == 0) {
    out += "下册";
  }
  return out;
}

}  // namespace claw4::accelerator
