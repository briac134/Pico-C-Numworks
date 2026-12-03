#include "numworkscc/core.hpp"

extern "C" {
#include <eadk.h>
}

#include <algorithm>
#include <array>
#include <cstdint>
#include <string>

#if defined(PLATFORM_DEVICE)
extern "C" {
#include "storage.h"
}
#endif

#if defined(PLATFORM_DEVICE)
extern const char eadk_app_name[]
    __attribute__((section(".rodata.eadk_app_name"))) = "NW Compiler";
extern const std::uint32_t eadk_api_level
    __attribute__((section(".rodata.eadk_api_level"))) = 0;
#endif

namespace {
constexpr eadk_color_t kBackground = 0xffff;
constexpr eadk_color_t kText = 0x0000;
constexpr eadk_color_t kMuted = 0x8410;
constexpr eadk_color_t kSelection = 0xd6ba;
constexpr eadk_color_t kStripe = 0xf7de;
constexpr eadk_color_t kHeader = 0xfda6;
constexpr eadk_color_t kFooter = 0xf7be;
constexpr eadk_color_t kWhite = 0xffff;
constexpr eadk_color_t kRed = 0xf800;
constexpr std::size_t kMaxSource = 512;

constexpr std::uint16_t kCharacterWidth = 7;
constexpr std::uint16_t kLineNumberX = 4;
constexpr std::uint16_t kSourceX = 24;
constexpr std::size_t kVisibleCharacters = (320 - kSourceX) / kCharacterWidth;
constexpr std::size_t kScriptCount = 5;

#if defined(PLATFORM_DEVICE)
std::string storage_name(std::size_t index) {
  return "nwcc-" + std::to_string(index) + ".c";
}

std::string storage_script_name(std::size_t index) {
  return "nwcc-name-" + std::to_string(index) + ".txt";
}
#endif

void load_scripts(std::array<std::string, kScriptCount> &sources,
                  std::size_t &count) {
#if defined(PLATFORM_DEVICE)
  if (extapp_calculatorModel() == 0)
    return;
  for (std::size_t index = 0; index < kScriptCount; ++index) {
    const auto name = storage_name(index);
    if (!extapp_fileExists(name.c_str()))
      continue;
    size_t length = 0;
    const char *content = extapp_fileRead(name.c_str(), &length);
    if (content == nullptr || length == 0 || length > kMaxSource)
      continue;
    sources[index].assign(content, length);
    if (!sources[index].empty() && sources[index].back() == '\0')
      sources[index].pop_back();
    count = std::max(count, index + 1);
  }
#else
  (void)sources;
  (void)count;
#endif
}

void save_script(std::size_t index, const std::string &source) {
#if defined(PLATFORM_DEVICE)
  if (extapp_calculatorModel() == 0 || index >= kScriptCount)
    return;
  const auto name = storage_name(index);
  if (extapp_fileExists(name.c_str()))
    extapp_fileErase(name.c_str());
  extapp_fileWrite(name.c_str(), source.c_str(), source.size() + 1);
#else
  (void)index;
  (void)source;
#endif
}

void erase_script(std::size_t index) {
#if defined(PLATFORM_DEVICE)
  if (extapp_calculatorModel() == 0 || index >= kScriptCount)
    return;
  const auto name = storage_name(index);
  if (extapp_fileExists(name.c_str()))
    extapp_fileErase(name.c_str());
#else
  (void)index;
#endif
}

void load_script_name(std::size_t index, std::string &name) {
#if defined(PLATFORM_DEVICE)
  const auto filename = storage_script_name(index);
  size_t length = 0;
  const char *content = extapp_fileRead(filename.c_str(), &length);
  if (content != nullptr && length > 0 && length <= 32) {
    name.assign(content, length);
    if (!name.empty() && name.back() == '\0')
      name.pop_back();
  }
#else
  (void)index;
  (void)name;
#endif
}

void save_script_name(std::size_t index, const std::string &name) {
#if defined(PLATFORM_DEVICE)
  const auto filename = storage_script_name(index);
  if (extapp_fileExists(filename.c_str()))
    extapp_fileErase(filename.c_str());
  extapp_fileWrite(filename.c_str(), name.c_str(), name.size() + 1);
#else
  (void)index;
  (void)name;
#endif
}

void erase_script_name(std::size_t index) {
#if defined(PLATFORM_DEVICE)
  const auto filename = storage_script_name(index);
  if (extapp_fileExists(filename.c_str()))
    extapp_fileErase(filename.c_str());
#else
  (void)index;
#endif
}

void draw(const std::string &text, std::uint16_t y,
          eadk_color_t color = kText) {
  eadk_display_draw_string(text.c_str(), {4, y}, false, color, kBackground);
}

bool pressed(eadk_keyboard_state_t now, eadk_keyboard_state_t previous,
             eadk_key_t key) {
  return eadk_keyboard_key_down(now, key) &&
         !eadk_keyboard_key_down(previous, key);
}

void wait_for_keyboard_release() {
  while (eadk_keyboard_scan() != 0)
    eadk_timing_msleep(20);
}

void render_editor(const std::string &source, std::size_t cursor) {
  eadk_display_push_rect_uniform(eadk_screen_rect, kBackground);
  eadk_display_push_rect_uniform({0, 0, 320, 18}, kHeader);
  eadk_display_draw_string("C SCRIPTS", {126, 2}, false, kWhite, kHeader);
  std::size_t cursor_line = 0;
  for (std::size_t position = 0; position < cursor && position < source.size();
       ++position) {
    if (source[position] == '\n')
      ++cursor_line;
  }
  constexpr std::size_t kVisibleLines = (240 - 24) / 19;
  const std::size_t first_line =
      cursor_line >= kVisibleLines ? cursor_line - kVisibleLines + 1 : 0;
  std::size_t start = 0;
  for (std::size_t line = 0; line < first_line; ++line) {
    const auto newline = source.find('\n', start);
    if (newline == std::string::npos)
      break;
    start = newline + 1;
  }
  std::uint16_t y = 24;
  for (std::size_t line = first_line;
       line < first_line + kVisibleLines && start <= source.size(); ++line) {
    const auto end = source.find('\n', start);
    std::string text = source.substr(
        start, end == std::string::npos ? source.size() - start : end - start);
    const auto line_end = end == std::string::npos ? source.size() : end;
    std::size_t column = 0;
    if (cursor >= start && cursor <= line_end) {
      column = cursor - start;
    }
    const std::size_t offset =
        column >= kVisibleCharacters ? column - kVisibleCharacters + 1 : 0;
    if (offset > 0) {
      text.erase(0, offset);
    }
    if (text.size() > kVisibleCharacters)
      text.resize(kVisibleCharacters);
    eadk_display_draw_string(std::to_string(line + 1).c_str(),
                             {kLineNumberX, y}, false, kMuted, kBackground);
    eadk_display_draw_string(text.c_str(), {kSourceX, y}, false, kText,
                             kBackground);
    if (cursor >= start && cursor <= line_end) {
      column = cursor - start - offset;
      eadk_display_push_rect_uniform(
          {static_cast<std::uint16_t>(kSourceX + column * kCharacterWidth), y,
           2, 15},
          kSelection);
    }
    y += 19;
    if (end == std::string::npos)
      break;
    start = end + 1;
  }
}

std::size_t move_vertical(const std::string &source, std::size_t cursor,
                          int direction) {
  const auto current_start = source.rfind('\n', cursor == 0 ? 0 : cursor - 1);
  const std::size_t line_start =
      current_start == std::string::npos ? 0 : current_start + 1;
  const auto current_end = source.find('\n', line_start);
  const std::size_t line_end =
      current_end == std::string::npos ? source.size() : current_end;
  const std::size_t column = cursor - line_start;

  if (direction < 0) {
    if (line_start == 0)
      return cursor;
    const auto previous_end = line_start - 1;
    const auto previous_start =
        source.rfind('\n', previous_end == 0 ? 0 : previous_end - 1);
    const std::size_t target_start =
        previous_start == std::string::npos ? 0 : previous_start + 1;
    return target_start + std::min(column, previous_end - target_start);
  }

  if (line_end == source.size())
    return cursor;
  const std::size_t next_start = line_end + 1;
  const auto next_end = source.find('\n', next_start);
  const std::size_t next_line_end =
      next_end == std::string::npos ? source.size() : next_end;
  return next_start + std::min(column, next_line_end - next_start);
}

enum class Modifier {
  Default,
  Shift,
  Alpha,
  ShiftAlpha,
  AlphaLock,
  ShiftAlphaLock
};

bool is_shift(Modifier modifier) {
  return modifier == Modifier::Shift || modifier == Modifier::ShiftAlpha ||
         modifier == Modifier::ShiftAlphaLock;
}

bool is_alpha(Modifier modifier) {
  return modifier == Modifier::Alpha || modifier == Modifier::ShiftAlpha ||
         modifier == Modifier::AlphaLock ||
         modifier == Modifier::ShiftAlphaLock;
}

bool is_lock(Modifier modifier) {
  return modifier == Modifier::AlphaLock ||
         modifier == Modifier::ShiftAlphaLock;
}

void update_modifier(Modifier &modifier, eadk_key_t key) {
  if (key == eadk_key_shift) {
    switch (modifier) {
    case Modifier::Default:
      modifier = Modifier::Shift;
      break;
    case Modifier::Shift:
      modifier = Modifier::Default;
      break;
    case Modifier::Alpha:
      modifier = Modifier::ShiftAlpha;
      break;
    case Modifier::ShiftAlpha:
      modifier = Modifier::Alpha;
      break;
    case Modifier::AlphaLock:
      modifier = Modifier::ShiftAlphaLock;
      break;
    case Modifier::ShiftAlphaLock:
      modifier = Modifier::AlphaLock;
      break;
    }
  } else if (key == eadk_key_alpha) {
    switch (modifier) {
    case Modifier::Default:
      modifier = Modifier::Alpha;
      break;
    case Modifier::Shift:
      modifier = Modifier::ShiftAlpha;
      break;
    case Modifier::Alpha:
      modifier = Modifier::AlphaLock;
      break;
    case Modifier::ShiftAlpha:
      modifier = Modifier::ShiftAlphaLock;
      break;
    case Modifier::AlphaLock:
    case Modifier::ShiftAlphaLock:
      modifier = Modifier::Default;
      break;
    }
  }
}

std::string typed_text(eadk_key_t pressed_key, Modifier modifier) {
  const auto hit = [&](eadk_key_t key) { return pressed_key == key; };
  const bool alpha = is_alpha(modifier);
  const bool shift = is_shift(modifier);
  if (alpha && shift) {
    const struct Letter {
      eadk_key_t key;
      char value;
    } letters[] = {{eadk_key_exp, 'A'},
                   {eadk_key_ln, 'B'},
                   {eadk_key_log, 'C'},
                   {eadk_key_imaginary, 'D'},
                   {eadk_key_comma, 'E'},
                   {eadk_key_power, 'F'},
                   {eadk_key_sine, 'G'},
                   {eadk_key_cosine, 'H'},
                   {eadk_key_tangent, 'I'},
                   {eadk_key_pi, 'J'},
                   {eadk_key_sqrt, 'K'},
                   {eadk_key_square, 'L'},
                   {eadk_key_seven, 'M'},
                   {eadk_key_eight, 'N'},
                   {eadk_key_nine, 'O'},
                   {eadk_key_left_parenthesis, 'P'},
                   {eadk_key_right_parenthesis, 'Q'},
                   {eadk_key_four, 'R'},
                   {eadk_key_five, 'S'},
                   {eadk_key_six, 'T'},
                   {eadk_key_multiplication, 'U'},
                   {eadk_key_division, 'V'},
                   {eadk_key_one, 'W'},
                   {eadk_key_two, 'X'},
                   {eadk_key_three, 'Y'},
                   {eadk_key_plus, 'Z'}};
    for (const auto &letter : letters) {
      if (hit(letter.key))
        return std::string(1, letter.value);
    }
    if (hit(eadk_key_toolbox))
      return "'";
    return {};
  }
  if (alpha) {
    // Alpha letters follow the labels shown on the calculator keyboard.
    const struct Letter {
      eadk_key_t key;
      char value;
    } letters[] = {{eadk_key_exp, 'a'},
                   {eadk_key_ln, 'b'},
                   {eadk_key_log, 'c'},
                   {eadk_key_imaginary, 'd'},
                   {eadk_key_comma, 'e'},
                   {eadk_key_power, 'f'},
                   {eadk_key_sine, 'g'},
                   {eadk_key_cosine, 'h'},
                   {eadk_key_tangent, 'i'},
                   {eadk_key_pi, 'j'},
                   {eadk_key_sqrt, 'k'},
                   {eadk_key_square, 'l'},
                   {eadk_key_seven, 'm'},
                   {eadk_key_eight, 'n'},
                   {eadk_key_nine, 'o'},
                   {eadk_key_left_parenthesis, 'p'},
                   {eadk_key_right_parenthesis, 'q'},
                   {eadk_key_four, 'r'},
                   {eadk_key_five, 's'},
                   {eadk_key_six, 't'},
                   {eadk_key_multiplication, 'u'},
                   {eadk_key_division, 'v'},
                   {eadk_key_one, 'w'},
                   {eadk_key_two, 'x'},
                   {eadk_key_three, 'y'},
                   {eadk_key_plus, 'z'}};
    for (const auto &letter : letters) {
      if (hit(letter.key))
        return std::string(1, letter.value);
    }
    if (hit(eadk_key_xnt))
      return ":";
    if (hit(eadk_key_var))
      return ";";
    if (hit(eadk_key_toolbox))
      return "\"";
    if (hit(eadk_key_backspace))
      return "%";
    if (hit(eadk_key_minus))
      return " ";
    if (hit(eadk_key_zero))
      return "?";
    if (hit(eadk_key_dot))
      return "!";
    if (hit(eadk_key_ans))
      return "Ans";
    if (hit(eadk_key_exe))
      return "&";
    return {};
  }
  if (shift) {
    const struct ShiftMapping {
      eadk_key_t key;
      const char *value;
    } mappings[] = {{eadk_key_exp, "["},         {eadk_key_ln, "]"},
                    {eadk_key_log, "{"},         {eadk_key_imaginary, "}"},
                    {eadk_key_comma, "_"},       {eadk_key_power, "->"},
                    {eadk_key_sine, "asin("},    {eadk_key_cosine, "acos("},
                    {eadk_key_tangent, "atan("}, {eadk_key_pi, "="},
                    {eadk_key_sqrt, "<"},        {eadk_key_square, ">"}};
    for (const auto &mapping : mappings) {
      if (hit(mapping.key))
        return mapping.value;
    }
    return {};
  }
  const struct Mapping {
    eadk_key_t key;
    const char *value;
  } mappings[] = {{eadk_key_zero, "0"},
                  {eadk_key_one, "1"},
                  {eadk_key_two, "2"},
                  {eadk_key_three, "3"},
                  {eadk_key_four, "4"},
                  {eadk_key_five, "5"},
                  {eadk_key_six, "6"},
                  {eadk_key_seven, "7"},
                  {eadk_key_eight, "8"},
                  {eadk_key_nine, "9"},
                  {eadk_key_plus, "+"},
                  {eadk_key_minus, "-"},
                  {eadk_key_multiplication, "*"},
                  {eadk_key_division, "/"},
                  {eadk_key_left_parenthesis, "("},
                  {eadk_key_right_parenthesis, ")"},
                  {eadk_key_exp, "^"},
                  {eadk_key_imaginary, "i"},
                  {eadk_key_pi, "="},
                  {eadk_key_comma, ","},
                  {eadk_key_dot, "."},
                  {eadk_key_exe, "\n"},
                  {eadk_key_sine, "sin("},
                  {eadk_key_cosine, "cos("},
                  {eadk_key_tangent, "tan("},
                  {eadk_key_sqrt, "<"},
                  {eadk_key_square, ">"}};
  for (const auto &mapping : mappings) {
    if (hit(mapping.key))
      return mapping.value;
  }
  return {};
}

struct InputUiContext {
  std::string *output;
};

void draw_output(const std::string &output, std::uint16_t first_y = 35,
                 std::uint16_t bottom = 210) {
  std::size_t start = 0;
  std::uint16_t y = first_y;
  while (start < output.size() && y < bottom) {
    const auto end = output.find('\n', start);
    const auto line = output.substr(
        start, end == std::string::npos ? output.size() - start : end - start);
    draw(line, y, kText);
    y += 19;
    if (end == std::string::npos)
      break;
    start = end + 1;
  }
}

bool read_input_line(std::string &line, void *context) {
  line.clear();
  Modifier modifier = Modifier::Default;
  auto *ui = static_cast<InputUiContext *>(context);
  wait_for_keyboard_release();
  eadk_keyboard_state_t previous = eadk_keyboard_scan();
  while (true) {
    eadk_display_push_rect_uniform(eadk_screen_rect, kBackground);
    eadk_display_push_rect_uniform({0, 0, 320, 29}, kHeader);
    eadk_display_draw_string("PYTHON", {139, 6}, false, kWhite, kHeader);
    std::size_t output_lines = 0;
    if (ui != nullptr && ui->output != nullptr && !ui->output->empty()) {
      output_lines = static_cast<std::size_t>(
          std::count(ui->output->begin(), ui->output->end(), '\n'));
      if (ui->output->back() != '\n')
        ++output_lines;
      draw_output(*ui->output, 35, 210);
    }
    const auto prompt_y = static_cast<std::uint16_t>(
        35 + std::min<std::size_t>(output_lines, 8) * 19);
    draw(">>> " + line, prompt_y, kText);
    const auto keys = eadk_keyboard_scan();
    if (pressed(keys, previous, eadk_key_home) ||
        pressed(keys, previous, eadk_key_back))
      return false;
    if (pressed(keys, previous, eadk_key_exe)) {
      if (ui != nullptr && ui->output != nullptr)
        *ui->output += ">>> " + line + "\n";
      return true;
    }
    if (pressed(keys, previous, eadk_key_alpha)) {
      update_modifier(modifier, eadk_key_alpha);
      previous = keys;
      eadk_timing_msleep(150);
      continue;
    }
    if (pressed(keys, previous, eadk_key_shift)) {
      update_modifier(modifier, eadk_key_shift);
      previous = keys;
      eadk_timing_msleep(150);
      continue;
    }
    if (pressed(keys, previous, eadk_key_backspace)) {
      if (!line.empty())
        line.pop_back();
      previous = keys;
      eadk_timing_msleep(150);
      continue;
    }
    int pressed_index = -1;
    const auto newly_pressed = keys & ~previous;
    for (int index = 0; index < 64; ++index) {
      if ((newly_pressed & (static_cast<eadk_keyboard_state_t>(1) << index)) !=
          0) {
        pressed_index = index;
        break;
      }
    }
    const std::string text =
        pressed_index < 0
            ? std::string()
            : typed_text(static_cast<eadk_key_t>(pressed_index), modifier);
    if (!text.empty() && line.size() + text.size() < 240)
      line += text;
    previous = keys;
    eadk_timing_msleep(30);
  }
}

void render_result(const nwcc::CompileResult &result) {
  eadk_display_push_rect_uniform(eadk_screen_rect, kBackground);
  eadk_display_push_rect_uniform({0, 0, 320, 29}, kHeader);
  eadk_display_draw_string("PYTHON", {139, 6}, false, kWhite, kHeader);
  if (!result.ok()) {
    draw("Compile error", 40, kRed);
    if (!result.diagnostics.empty()) {
      const auto &diagnostic = result.diagnostics.front();
      draw(std::to_string(diagnostic.line) + ":" +
               std::to_string(diagnostic.column),
           59);
      draw(diagnostic.message, 82);
    }
  } else {
    std::string output;
    std::string error;
    InputUiContext input_context{&output};
    if (!nwcc::Runtime(result.bytecode)
             .run(output, error, read_input_line, &input_context)) {
      draw("Runtime error", 40, kRed);
      draw(error, 63);
    } else {
      draw_output(output, 35, 210);
    }
  }
}

void wait_for_result_key() {
  eadk_keyboard_state_t previous = eadk_keyboard_scan();
  while (true) {
    const auto keys = eadk_keyboard_scan();
    if (pressed(keys, previous, eadk_key_back) ||
        pressed(keys, previous, eadk_key_home))
      return;
    previous = keys;
    eadk_timing_msleep(20);
  }
}

void run_script_in_console(std::size_t selected_script,
                           const std::string &source) {
  const auto result = nwcc::compile(source);
  if (!result.ok()) {
    render_result(result);
    wait_for_result_key();
    return;
  }
  std::string output;
  std::string error;
  InputUiContext input_context{&output};
  const bool ok = nwcc::Runtime(result.bytecode)
                      .run(output, error, read_input_line, &input_context);
  save_script(selected_script, source);
  eadk_display_push_rect_uniform(eadk_screen_rect, kBackground);
  eadk_display_push_rect_uniform({0, 0, 320, 29}, kHeader);
  eadk_display_draw_string("PYTHON", {139, 6}, false, kWhite, kHeader);
  if (!ok) {
    draw("Runtime error", 40, kRed);
    draw(error, 63, kText);
  } else {
    draw_output(output, 35, 210);
  }
  wait_for_result_key();
}

enum class ScriptOption { Run, Rename, Delete };

void render_script_options(const std::string &script_name,
                           ScriptOption option) {
  const char *labels[] = {"Run script", "Rename", "Delete script"};
  eadk_display_push_rect_uniform(eadk_screen_rect, kBackground);
  eadk_display_push_rect_uniform({0, 0, 320, 18}, kHeader);
  eadk_display_draw_string("C SCRIPTS", {132, 2}, false, kWhite, kHeader);
  draw("Script options", 27, kMuted);
  const auto selected_option = static_cast<std::size_t>(option);
  for (std::size_t index = 0; index < 3; ++index) {
    const auto y = static_cast<std::uint16_t>(51 + index * 38);
    const auto row_color = index == selected_option ? kSelection : kBackground;
    eadk_display_push_rect_uniform({16, y, 288, 36}, row_color);
    eadk_display_draw_string(labels[index], {24, static_cast<std::uint16_t>(y + 10)},
                             false, kText, row_color);
  }
  eadk_display_push_rect_uniform({0, 212, 320, 28}, kFooter);
  draw(script_name + "   BACK: list", 218, kText);
}

bool script_options(const std::string &script_name, ScriptOption &option) {
  option = ScriptOption::Run;
  eadk_keyboard_state_t previous = eadk_keyboard_scan();
  while (true) {
    render_script_options(script_name, option);
    const auto keys = eadk_keyboard_scan();
    if (pressed(keys, previous, eadk_key_back))
      return false;
    if (pressed(keys, previous, eadk_key_up)) {
      option = option == ScriptOption::Run
                   ? ScriptOption::Delete
                   : static_cast<ScriptOption>(static_cast<int>(option) - 1);
    } else if (pressed(keys, previous, eadk_key_down)) {
      option = option == ScriptOption::Delete
                   ? ScriptOption::Run
                   : static_cast<ScriptOption>(static_cast<int>(option) + 1);
    } else if (pressed(keys, previous, eadk_key_ok) ||
               pressed(keys, previous, eadk_key_exe)) {
      return true;
    }
    previous = keys;
    eadk_timing_msleep(25);
  }
}

bool rename_script(std::string &name) {
  std::string draft = name;
  Modifier modifier = Modifier::Default;
  eadk_keyboard_state_t previous = eadk_keyboard_scan();
  while (true) {
    eadk_display_push_rect_uniform(eadk_screen_rect, kBackground);
    eadk_display_push_rect_uniform({0, 0, 320, 18}, kHeader);
    eadk_display_draw_string("Rename script", {112, 2}, false, kText, kHeader);
    draw(draft, 70, kText);
    eadk_display_push_rect_uniform({0, 212, 320, 28}, kFooter);
    draw("EXE: save    BACK: cancel", 218, kText);
    const auto keys = eadk_keyboard_scan();
    int pressed_index = -1;
    const auto newly_pressed = keys & ~previous;
    for (int index = 63; index >= 0; --index) {
      if ((newly_pressed & (static_cast<eadk_keyboard_state_t>(1) << index)) !=
          0) {
        pressed_index = index;
        break;
      }
    }
    const auto pressed_key = static_cast<eadk_key_t>(pressed_index);
    if (pressed(keys, previous, eadk_key_back))
      return false;
    if (pressed(keys, previous, eadk_key_exe)) {
      if (!draft.empty()) {
        name = draft;
        return true;
      }
    } else if (pressed(keys, previous, eadk_key_alpha) ||
               pressed(keys, previous, eadk_key_shift)) {
      update_modifier(modifier, pressed(keys, previous, eadk_key_alpha)
                                   ? eadk_key_alpha
                                   : eadk_key_shift);
    } else if (pressed(keys, previous, eadk_key_backspace)) {
      if (!draft.empty())
        draft.pop_back();
    } else if (pressed_index >= 0) {
      const auto text = typed_text(pressed_key, modifier);
      if (!text.empty() && draft.size() + text.size() <= 24)
        draft += text;
      if (!text.empty() && !is_lock(modifier))
        modifier = Modifier::Default;
    }
    previous = keys;
    eadk_timing_msleep(25);
  }
}

void render_selector(const std::array<std::string, 5> &names, std::size_t count,
                     std::size_t selected, bool console_selected) {
  eadk_display_push_rect_uniform(eadk_screen_rect, kBackground);
  eadk_display_push_rect_uniform({0, 0, 320, 18}, kHeader);
    eadk_display_draw_string("C SCRIPTS", {126, 2}, false, kWhite, kHeader);
  eadk_display_push_rect_uniform({0, 18, 320, 194}, kBackground);
  eadk_display_push_rect_uniform({0, 212, 320, 28}, kFooter);
  for (std::size_t index = 0; index < count; ++index) {
    const auto row_y = static_cast<std::uint16_t>(18 + index * 32);
    const auto row_color = index == selected
                               ? kSelection
                               : (index % 2 == 0 ? kStripe : kBackground);
    eadk_display_push_rect_uniform({0, row_y, 320, 32}, row_color);
    eadk_display_draw_string(names[index].c_str(),
                             {12, static_cast<std::uint16_t>(row_y + 9)},
                             false, kText, row_color);
    eadk_display_draw_string("...",
                             {294, static_cast<std::uint16_t>(row_y + 9)},
                             false, kMuted, row_color);
  }
  const auto button_color = console_selected ? kSelection : kBackground;
  eadk_display_push_rect_uniform({38, 216, 244, 21}, button_color);
  eadk_display_draw_string("Console", {132, 219}, false, kText, button_color);
}

bool edit_script(std::size_t selected_script, std::string &source) {
  std::size_t cursor = source.size();
  eadk_keyboard_state_t keys_seen_up = 0;
  Modifier modifier = Modifier::Default;
  int repeat_key = -1;
  int repeat_ticks = 0;

  while (true) {
    render_editor(source, cursor);
    while (true) {
      const auto keys = eadk_keyboard_scan();
      keys_seen_up |= ~keys;
      const auto newly_pressed = keys_seen_up & keys;
      int pressed_index = -1;
      if (newly_pressed != 0) {
        for (int index = 63; index >= 0; --index) {
          if ((newly_pressed &
               (static_cast<eadk_keyboard_state_t>(1) << index)) != 0) {
            pressed_index = index;
            break;
          }
        }
      }

      bool repeated = false;
      if (pressed_index < 0 && repeat_key >= 0 &&
          eadk_keyboard_key_down(keys, static_cast<eadk_key_t>(repeat_key))) {
        ++repeat_ticks;
        repeated = repeat_ticks >= 35 && (repeat_ticks - 35) % 7 == 0;
      } else if (pressed_index < 0) {
        repeat_key = -1;
        repeat_ticks = 0;
      }
      if (pressed_index < 0 && !repeated) {
        eadk_timing_msleep(10);
        continue;
      }
      if (pressed_index >= 0) {
        keys_seen_up &=
            ~(static_cast<eadk_keyboard_state_t>(1) << pressed_index);
      } else {
        pressed_index = repeat_key;
      }
      const auto pressed_key = static_cast<eadk_key_t>(pressed_index);
      bool changed = false;
      if (pressed_key == eadk_key_home)
        return true;
      if (pressed_key == eadk_key_back)
        return false;
      if (pressed_key == eadk_key_left || pressed_key == eadk_key_right ||
          pressed_key == eadk_key_up || pressed_key == eadk_key_down) {
        repeat_key = pressed_index;
        if (!repeated)
          repeat_ticks = 0;
      } else if (!repeated) {
        repeat_key = -1;
        repeat_ticks = 0;
      }
      if (pressed_key == eadk_key_alpha || pressed_key == eadk_key_shift) {
        update_modifier(modifier, pressed_key);
        changed = true;
      }
      if (pressed_key == eadk_key_left && cursor > 0) {
        --cursor;
        changed = true;
      }
      if (pressed_key == eadk_key_right && cursor < source.size()) {
        ++cursor;
        changed = true;
      }
      if (pressed_key == eadk_key_up) {
        const auto next_cursor = move_vertical(source, cursor, -1);
        changed = next_cursor != cursor;
        cursor = next_cursor;
      }
      if (pressed_key == eadk_key_down) {
        const auto next_cursor = move_vertical(source, cursor, 1);
        changed = next_cursor != cursor;
        cursor = next_cursor;
      }
      Modifier event_modifier = modifier;
      if (eadk_keyboard_key_down(keys, eadk_key_shift) &&
          !is_shift(event_modifier)) {
        update_modifier(event_modifier, eadk_key_shift);
      }
      if (eadk_keyboard_key_down(keys, eadk_key_alpha) &&
          !is_alpha(event_modifier)) {
        update_modifier(event_modifier, eadk_key_alpha);
      }
      if (pressed_key == eadk_key_backspace && !is_alpha(event_modifier) &&
          !is_shift(event_modifier) && cursor > 0) {
        source.erase(cursor - 1, 1);
        --cursor;
        changed = true;
        save_script(selected_script, source);
      }
      if (pressed_key == eadk_key_ok) {
        save_script(selected_script, source);
        return false;
      }
      const std::string text = typed_text(pressed_key, event_modifier);
      if (!text.empty() && source.size() + text.size() <= kMaxSource) {
        source.insert(cursor, text);
        cursor += text.size();
        if (!is_lock(event_modifier)) {
          modifier = Modifier::Default;
        } else if (is_shift(event_modifier)) {
          modifier = Modifier::AlphaLock;
        }
        changed = true;
        save_script(selected_script, source);
      }
      if (changed)
        render_editor(source, cursor);
      eadk_timing_msleep(10);
    }
  }
}
} // namespace

// main.c file inside the app
int main() {
  const std::string default_source = "#include <stdio.h>\n"
                                     "\n"
                                     "int main(void) {\n"
                                     "  int number;\n"
                                     "  int total = 0;\n"
                                     "\n"
                                     "  printf(\"NumWorks C demo\\n\");\n"
                                     "  printf(\"Enter a number: \");\n"
                                     "\n"
                                     "  if (scanf(\"%d\", &number) != 1) {\n"
                                     "    printf(\"Invalid input\\n\");\n"
                                     "    return 1;\n"
                                     "  }\n"
                                     "\n"
                                     "  for (int i = 1; i <= number; i++) {\n"
                                     "    total = total + i;\n"
                                     "  }\n"
                                     "\n"
                                     "  printf(\"\\n\\nSum from 1 to %d= %d\\n\", number, total);\n"
                                     "  return 0;\n"
                                     "}\n";


  std::array<std::string, kScriptCount> names = {
      "main.c", "script2.c", "script3.c", "script4.c", "script5.c"};
  std::array<std::string, kScriptCount> sources;
  sources[0] = default_source;
  std::size_t count = 1;
  std::size_t selected = 0;
  bool console_selected = false;
#if defined(PLATFORM_DEVICE)
  std::array<bool, kScriptCount> script_used = {};
  if (extapp_calculatorModel() != 0) {
    for (std::size_t index = 0; index < kScriptCount; ++index) {
      script_used[index] = extapp_fileExists(storage_name(index).c_str());
      if (script_used[index])
        count = std::max(count, index + 1);
    }
    if (script_used[0]) {
      size_t length = 0;
      const char *content = extapp_fileRead(storage_name(0).c_str(), &length);
      if (content != nullptr && length > 0 && length <= kMaxSource) {
        sources[0].assign(content, length);
        if (sources[0].back() == '\0')
          sources[0].pop_back();
      }
    }
  }
#endif
  load_scripts(sources, count);
  for (std::size_t index = 0; index < count; ++index)
    load_script_name(index, names[index]);
  wait_for_keyboard_release();

  while (true) {
    render_selector(names, count, selected, console_selected);
    eadk_keyboard_state_t previous = eadk_keyboard_scan();
    while (true) {
      const auto keys = eadk_keyboard_scan();
      if (pressed(keys, previous, eadk_key_home))
        return 0;
      if (pressed(keys, previous, eadk_key_up)) {
        if (console_selected) {
          console_selected = false;
        } else if (selected > 0) {
          --selected;
        }
        render_selector(names, count, selected, console_selected);
        previous = keys;
        eadk_timing_msleep(30);
        continue;
      }
      if (pressed(keys, previous, eadk_key_down)) {
        if (console_selected) {
          // Keep the console button selected at the bottom of the list.
        } else if (selected + 1 < count) {
          ++selected;
        } else {
          console_selected = true;
        }
        render_selector(names, count, selected, console_selected);
        previous = keys;
        eadk_timing_msleep(30);
        continue;
      }
      if (pressed(keys, previous, eadk_key_ok) && console_selected) {
        run_script_in_console(selected, sources[selected]);
        break;
      }
      if (pressed(keys, previous, eadk_key_ok) && !console_selected) {
        edit_script(selected, sources[selected]);
        break;
      }
      if ((pressed(keys, previous, eadk_key_plus) ||
           pressed(keys, previous, eadk_key_right)) &&
          !console_selected) {
        ScriptOption option = ScriptOption::Run;
        if (!script_options(names[selected], option)) {
          render_selector(names, count, selected, console_selected);
          previous = eadk_keyboard_scan();
          continue;
        }
        if (option == ScriptOption::Run) {
          run_script_in_console(selected, sources[selected]);
        } else if (option == ScriptOption::Rename) {
          if (rename_script(names[selected]))
            save_script_name(selected, names[selected]);
        } else if (count > 1) {
          for (std::size_t index = selected; index + 1 < count; ++index) {
            sources[index] = sources[index + 1];
            names[index] = names[index + 1];
            save_script(index, sources[index]);
            save_script_name(index, names[index]);
          }
          erase_script(count - 1);
          erase_script_name(count - 1);
#if defined(PLATFORM_DEVICE)
          script_used[count - 1] = false;
#endif
          --count;
          if (selected >= count)
            selected = count - 1;
        }
        break;
      }
      if (pressed(keys, previous, eadk_key_plus) && count < sources.size()) {
        sources[count].clear();
        names[count] = "script" + std::to_string(count + 1) + ".c";
#if defined(PLATFORM_DEVICE)
        script_used[count] = true;
#endif
        save_script(count, sources[count]);
        ++count;
        selected = count - 1;
        while (eadk_keyboard_key_down(eadk_keyboard_scan(), eadk_key_plus))
          eadk_timing_msleep(20);
        break;
      }
      if (pressed(keys, previous, eadk_key_backspace) && count > 1) {
        for (std::size_t index = selected; index + 1 < count; ++index) {
          sources[index] = sources[index + 1];
          names[index] = names[index + 1];
          save_script(index, sources[index]);
          save_script_name(index, names[index]);
        }
        erase_script(count - 1);
        erase_script_name(count - 1);
#if defined(PLATFORM_DEVICE)
        script_used[count - 1] = false;
#endif
        --count;
        if (selected >= count)
          selected = count - 1;
        break;
      }
      previous = keys;
      eadk_timing_msleep(30);
    }
  }
}
