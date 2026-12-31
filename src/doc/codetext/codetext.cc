// codetext.cc – see codetext.h.
// SPDX-License-Identifier: MIT
#include "doc/codetext/codetext.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstddef>
#include <iterator>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace gps::doc {
namespace {

constexpr std::size_t kNone = std::string_view::npos;

bool Space(char c) { return std::isspace(static_cast<unsigned char>(c)) != 0; }
bool InName(char c) {
  return std::isalnum(static_cast<unsigned char>(c)) != 0 || c == '_';
}

std::string_view Trimmed(std::string_view text) {
  while (!text.empty() && Space(text.front())) text.remove_prefix(1);
  while (!text.empty() && Space(text.back())) text.remove_suffix(1);
  return text;
}

struct Literal {
  std::string text;      // as the program has it
  std::size_t past = 0;  // where the code goes on
};

// What a string of Python or C is worth: \n, \", and a line that goes on. A
// backslash before anything else is GStreamer's.
std::string Unescaped(std::string_view text) {
  std::string out;
  for (std::size_t i = 0; i < text.size(); ++i) {
    const char next = i + 1 < text.size() ? text[i + 1] : '\0';
    if (text[i] != '\\' || next == '\0') {
      out += text[i];
      continue;
    }
    ++i;
    switch (next) {
      case 'n':
        out += '\n';
        break;
      case 't':
        out += '\t';
        break;
      case '\n':
        break;
      case '"':
      case '\'':
      case '\\':
        out += next;
        break;
      default:
        (out += '\\') += next;
    }
  }
  return out;
}

// R"name( … )name" of C++, from its quote on.
std::optional<Literal> RawOfCpp(std::string_view code, std::size_t quote) {
  const std::size_t open = code.find_first_of("( \\\n\"", quote + 1);
  if (open == kNone || code[open] != '(') return std::nullopt;
  const std::string end =
      ")" + std::string(code.substr(quote + 1, open - quote - 1)) + "\"";
  const std::size_t close = code.find(end, open);
  if (close == kNone) return std::nullopt;
  return Literal{std::string(code.substr(open + 1, close - open - 1)),
                 close + end.size()};
}

// The string whose quote stands here, behind a prefix such as r, f or u8.
// nullopt when it does not end: an apostrophe is none.
std::optional<Literal> LiteralAt(std::string_view code, std::size_t quote,
                                 std::string_view prefix) {
  if (prefix.ends_with('R') && code[quote] == '"') {
    if (auto raw = RawOfCpp(code, quote)) return raw;
  }
  const std::string_view one = code.substr(quote, 1);
  const bool block =
      code.substr(quote + 1, 1) == one && code.substr(quote + 2, 1) == one;
  const std::string_view end = block ? code.substr(quote, 3) : one;
  const std::size_t begin = quote + end.size();
  for (std::size_t at = begin; at < code.size(); ++at) {
    if (code[at] == '\\') {
      ++at;
    } else if (code.substr(at, end.size()) == end) {
      const std::string_view text = code.substr(begin, at - begin);
      const bool raw = prefix.find_first_of("rR") != kNone;
      return Literal{raw ? std::string(text) : Unescaped(text),
                     at + end.size()};
    } else if (code[at] == '\n' && !block) {
      return std::nullopt;
    }
  }
  return std::nullopt;
}

// Where the comment that begins here ends; at when none does. A # opens one
// only at the start of a word.
std::size_t PastComment(std::string_view code, std::size_t at) {
  const std::string_view here = code.substr(at);
  if (here.starts_with("/*")) {
    const std::size_t end = code.find("*/", at + 2);
    return end == kNone ? code.size() : end + 2;
  }
  if (here.starts_with("//") ||
      (here.starts_with("#") && (at == 0 || Space(code[at - 1])))) {
    return std::min(code.find('\n', at), code.size());
  }
  return at;
}

// A string and the code in front of it, back to the string before; comments
// are left out.
struct Piece {
  std::string before;
  std::string text;
};

std::vector<Piece> PiecesOf(std::string_view code) {
  std::vector<Piece> pieces;
  std::string before;
  for (std::size_t at = 0; at < code.size();) {
    if (const std::size_t past = PastComment(code, at); past != at) {
      before += ' ';
      at = past;
      continue;
    }
    std::size_t end = at;
    while (end < code.size() && InName(code[end])) ++end;
    const std::string_view word = code.substr(at, end - at);
    const bool quote =
        end < code.size() && (code[end] == '"' || code[end] == '\'');
    if (quote && word.find_first_not_of("rRfFbBuUL8") == kNone) {
      if (const auto literal = LiteralAt(code, end, word)) {
        pieces.push_back({std::exchange(before, ""), literal->text});
        at = literal->past;
        continue;
      }
    }
    if (word.empty()) end = at + 1;  // one sign that is part of no name
    before += code.substr(at, end - at);
    at = end;
  }
  return pieces;
}

// Whether the code in front of a string gives it to the program: name = "…",
// f("…"), return "…". An element's setting has no space before its =, and
// stands behind the element's name: text="…".
bool Given(std::string_view before) {
  before = Trimmed(before);
  if (before.empty()) return false;
  if (before.ends_with("return")) return true;
  if (std::string_view("([{,:+").find(before.back()) != kNone) return true;
  if (before.back() != '=') return false;
  before.remove_suffix(1);
  if (before.ends_with(' ') || before.ends_with('+')) return true;
  return Trimmed(before.substr(before.rfind('\n') + 1)).find(' ') == kNone;
}

// What stands between two strings that the program adds up; nullopt when they
// are two. comma: what a list is joined with (" ! ".join(["…", "…"])).
std::optional<std::string> Joint(std::string_view between,
                                 const std::string& comma) {
  between = Trimmed(between);
  if (between.empty() || between == "+" || between == "\\") return "";
  if (between == "," && !comma.empty()) return comma;
  if (between.ends_with("+=")) {  // the next line adds to the same name
    between = Trimmed(between.substr(between.front() == ';' ? 1 : 0));
    return between.find_first_of("(;") == kNone ? std::optional<std::string>("")
                                                : std::nullopt;
  }
  if (!between.starts_with('+') || !between.ends_with('+') ||
      between.find_first_of(";=") != kNone) {
    return std::nullopt;
  }
  between = Trimmed(between.substr(1, between.size() - 2));
  return "{" + std::string(between) + "}";
}

// Whether the code in front of a string ends in parse_launch(, by any of its
// names.
bool Launches(std::string_view before) {
  before = Trimmed(before);
  if (!before.ends_with('(')) return false;
  before = Trimmed(before.substr(0, before.size() - 1));
  std::size_t name = before.size();
  while (name > 0 && InName(before[name - 1])) --name;
  return before.substr(name).find("parse_launch") != kNone;
}

// A string as the program puts it together.
struct Whole {
  std::string text;
  bool launched = false;  // given to parse_launch: whatever it holds is one
  std::string comma;      // see Joint
};

std::vector<Whole> WholesOf(const std::vector<Piece>& pieces) {
  std::vector<Whole> out;
  bool open = true;  // the last of out is still being read
  for (const Piece& piece : pieces) {
    if (!out.empty() && open) {
      if (const auto joint = Joint(piece.before, out.back().comma)) {
        out.back().text += *joint + piece.text;
        continue;
      }
      if (Trimmed(out.back().text) == "!" &&
          piece.before.starts_with(".join(")) {
        out.back() = {piece.text, false, out.back().text};
        continue;
      }
    }
    const bool first = &piece == &pieces.front();
    open = Given(piece.before) || (first && Trimmed(piece.before).empty());
    if (open) out.push_back({piece.text, Launches(piece.before), ""});
  }
  return out;
}

std::ptrdiff_t LinksIn(const std::string& text) {
  std::istringstream words(text);
  return std::count(std::istream_iterator<std::string>(words), {}, "!");
}

}  // namespace

std::string PipelineInCode(std::string_view code) {
  std::string best;
  std::pair<bool, std::ptrdiff_t> most{false, 0};
  for (const Whole& whole : WholesOf(PiecesOf(code))) {
    const std::pair rank{whole.launched, LinksIn(whole.text)};
    if (rank <= most) continue;
    most = rank;
    best = whole.text;
  }
  return best;
}

bool IsCode(const std::string& path) {
  static constexpr std::array<std::string_view, 8> kEndings{
      ".py", ".c", ".cc", ".cpp", ".cxx", ".h", ".hh", ".hpp"};
  return std::ranges::any_of(kEndings, [&path](std::string_view ending) {
    return path.ends_with(ending);
  });
}

}  // namespace gps::doc
