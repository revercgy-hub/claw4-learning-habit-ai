// V6 Learning Accelerator text & math formula formatter for 720x720 LVGL screen.
// Portable C++17 (no platform/LVGL headers).
#pragma once

#include <string>
#include <string_view>

namespace claw4::accelerator {

struct FormattedText {
  std::string text;
  bool has_math = false;
  bool unsupported_formula = false;
};

// Converts Markdown emphasis (**bold**, *italic*, ###, >) and common middle-school
// LaTeX math ($...$, $$...$$) into clean UTF-8 text suitable for native LVGL labels.
// If a math expression contains complex unsupported LaTeX constructs (e.g. matrices,
// environments, unknown multi-arg macros) that cannot be faithfully rendered on a
// plain UTF-8 text label, `unsupported_formula` is set to true so the UI never
// presents a mangled/incomplete formula as a complete question.
FormattedText FormatAcceleratorText(std::string_view input);

}  // namespace claw4::accelerator
