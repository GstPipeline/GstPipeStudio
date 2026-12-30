// printer.cc – see tree.h: a value written back as the script has it.
// SPDX-License-Identifier: MIT

#include <cstddef>
#include <string>
#include <vector>

#include "forge/script/tree.h"

namespace gps::forge::script {
namespace {

// How tightly an expression holds together; a part that holds less tightly
// than its place needs gets brackets.
int Strength(const Expr& e) {
  switch (e.kind) {
    case Expr::Kind::kBinary:
      if (e.text == "or") return 1;
      if (e.text == "and") return 2;
      if (e.text == "+" || e.text == "-") return 5;
      if (e.text == "*" || e.text == "/" || e.text == "//" || e.text == "%") {
        return 6;
      }
      return 4;  // a comparison
    case Expr::Kind::kUnary:
      return e.text == "not" ? 3 : 7;
    case Expr::Kind::kMember:
    case Expr::Kind::kCall:
    case Expr::Kind::kIndex:
      return 8;
    default:
      return 9;
  }
}

std::string Quoted(const std::string& text) {
  std::string out = "\"";
  for (char c : text) {
    if (c == '"' || c == '\\') {
      out += '\\';
      out += c;
    } else if (c == '\n') {
      out += "\\n";
    } else if (c == '\t') {
      out += "\\t";
    } else {
      out += c;
    }
  }
  return out + "\"";
}

std::string Value(const Expr& e);

std::string Part(const Expr& e, int needs) {
  const std::string text = Value(e);
  return Strength(e) < needs ? "(" + text + ")" : text;
}

std::string Value(const Expr& e) {
  switch (e.kind) {
    case Expr::Kind::kNumber:
    case Expr::Kind::kName:
    case Expr::Kind::kBool:
      return e.text;
    case Expr::Kind::kString:
      return Quoted(e.text);
    case Expr::Kind::kMember:
      return Part(*e.args[0], 8) + "." + e.text;
    case Expr::Kind::kCall: {
      std::string text = Part(*e.args[0], 8) + "(";
      for (size_t i = 1; i < e.args.size(); ++i) {
        text += (i > 1 ? ", " : "") + Value(*e.args[i]);
      }
      return text + ")";
    }
    case Expr::Kind::kIndex:
      return Part(*e.args[0], 8) + "[" + Value(*e.args[1]) + "]";
    case Expr::Kind::kList: {
      std::string text;
      for (const auto& a : e.args) {
        text += (text.empty() ? "" : ", ") + Value(*a);
      }
      return "[" + text + "]";
    }
    case Expr::Kind::kUnary:
      return e.text == "not" ? "not " + Part(*e.args[0], 3)
                             : "-" + Part(*e.args[0], 7);
    case Expr::Kind::kBinary: {
      const int strength = Strength(e);
      const bool compare = strength == 4;
      return Part(*e.args[0], compare ? 5 : strength) + " " + e.text + " " +
             Part(*e.args[1], strength + 1);
    }
  }
  return "";
}

}  // namespace

std::string PrintValue(const Expr& value) { return Value(value); }

}  // namespace gps::forge::script
