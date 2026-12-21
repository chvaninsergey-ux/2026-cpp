#include "doctest.h"
#include "test_helpers.hpp"

#include <cstddef>
#include <string>
#include <vector>

namespace {

struct dump_case {
  const char* name;
  std::string input;
  std::string expected;
};

struct error_case {
  const char* name;
  std::string input;
  std::size_t line;
  std::size_t column;
  std::size_t max_depth = 96;
};

} // namespace

TEST_CASE("reference table: input bytes -> canonical compact bytes") {
  const std::vector<dump_case> cases = {
      {"null", "null", "null"},
      {"true", "true", "true"},
      {"false", "false", "false"},
      {"integer zero", "0", "0"},
      {"negative zero literal", "-0", "0"},
      {"integer 25", "25", "25"},
      {"real 25.0", "25.0", "2.5e+1"},
      {"real 2.50e1", "2.50e1", "2.5e+1"},
      {"real 0.5", "0.5", "5.0e-1"},
      {"real 1e10", "1e10", "1.0e+10"},
      {"real 1E-10", "1E-10", "1.0e-10"},
      {"u0041", R"("\u0041")", "\"A\""},
      {"escaped slash", R"("\/")", "\"/\""},
      {"newline and backslash", R"("A\n\\")", R"("A\n\\")"},
      {"u00e9 input escape", R"("\u00e9")", R"("\u00e9")"},
      {"e acute raw bytes", "\"\xC3\xA9\"", "\"\\u00e9\""},
      {"emoji raw bytes", "\"\xF0\x9F\x98\x80\"", "\"\\ud83d\\ude00\""},
      {"emoji surrogate input", R"("\uD83D\uDE00")", "\"\\ud83d\\ude00\""},
      {"NUL escape", R"("\u0000")", R"("\u0000")"},
      {"DEL escape", R"("\u007f")", R"("\u007f")"},
      {"tilde 0x7E", "\"~\"", "\"~\""},
      {"list", "[1,2,3]", "[1,2,3]"},
      {"table insertion order", R"({"b":1,"a":2})", R"({"b":1,"a":2})"},
      {"trailing comma list", "[1,2,]", "[1,2]"},
      {"trailing comma table", R"({"a":1,})", R"({"a":1})"},
      {"duplicate last wins", R"({"a":1,"a":2})", R"({"a":2})"},
      {"empty list", "[]", "[]"},
      {"empty table", "{}", "{}"},
  };

  for (const auto& c : cases) {
    INFO("reference dump case: " << c.name);
    const jilog::node n = testhelp::parse(c.input);
    CHECK(testhelp::dump_compact(n) == c.expected);
    // Эталонный вывод сам должен разбираться обратно в то же дерево.
    CHECK(testhelp::parse(c.expected) == n);
  }
}

TEST_CASE("reference table: input bytes -> exact error coordinate") {
  const std::vector<error_case> cases = {
      {"empty input", "", 1, 1},
      {"truncated table", "{", 1, 2},
      {"truncated list after comma", "[1,", 1, 4},
      {"missing colon", R"({"a" 1})", 1, 6},
      {"leading zero", "01", 1, 1},
      {"trailing dot", "1.", 1, 1},
      {"leading dot", ".5", 1, 1},
      {"empty exponent", "1e", 1, 1},
      {"leading plus", "+1", 1, 1},
      {"bare minus", "-", 1, 1},
      {"real overflow", "1e400", 1, 1},
      {"lone high surrogate", R"("\uD83D")", 1, 2},
      {"reversed surrogate pair", R"("\uDE00\uD83D")", 1, 2},
      {"truncated unicode escape", R"("\u12")", 1, 2},
      {"invalid escape", R"("\x41")", 1, 2},
      {"truncated UTF-8 in string", std::string("\"a\xC3"), 1, 3},
      {"truncated UTF-8 outside string", std::string("\xC3"), 1, 1},
      {"bad UTF-8 continuation", std::string("\xC3\x28"), 1, 1},
      {"code-point column after e-acute", "\"\xC3\xA9\" 1", 1, 5},
      {"CRLF starts a new line", "{\r\n \"a\" 1}", 2, 6},
      {"CR does not shift column", "{\r\"a\" 1}", 1, 6},
      {"tab occupies one column", "{\t\"a\" 1}", 1, 7},
      {"comment rejected (C=2)", "[1, // comment\n]", 1, 5},
      {"bare key rejected (C=2)", "{a:1}", 1, 2},
      {"second colon", R"({"a":1:2})", 1, 7},
      {"depth table limit", "[[[]]]", 1, 3, 2},
  };

  for (const auto& c : cases) {
    INFO("reference error case: " << c.name);
    const auto err = testhelp::catch_syntax_error(c.input, c.max_depth);
    CHECK(err.line == c.line);
    CHECK(err.column == c.column);
    CHECK(testhelp::has_error_prefix(err.message, c.line, c.column));
    const bool has_reason_word =
        err.message.find("ожидался") != std::string::npos ||
        err.message.find("ожидалось") != std::string::npos ||
        err.message.find("недопустим") != std::string::npos;
    CHECK(has_reason_word);
  }
}
