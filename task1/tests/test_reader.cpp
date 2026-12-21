#include "doctest.h"
#include "test_helpers.hpp"

#include <cstdint>
#include <string>
#include <string_view>

namespace {

void expect_err(std::string_view input, std::size_t line, std::size_t column,
                std::string_view reason_part = {}, std::size_t max_depth = 96) {
  const auto err = testhelp::catch_syntax_error(input, max_depth);
  CHECK(err.line == line);
  CHECK(err.column == column);
  CHECK(testhelp::has_error_prefix(err.message, line, column));
  if (!reason_part.empty()) {
    CHECK(err.message.find(std::string(reason_part)) != std::string::npos);
  }
}

std::string nested_lists(std::size_t depth) {
  return std::string(depth, '[') + std::string(depth, ']');
}

} // namespace

TEST_CASE("reader: all six node kinds at top level") {
  CHECK(testhelp::parse("null").get_kind() == jilog::node::kind::blank);
  CHECK(testhelp::parse("true").as_flag() == true);
  CHECK(testhelp::parse("false").as_flag() == false);
  CHECK(testhelp::parse("42").get_kind() == jilog::node::kind::number);
  CHECK(testhelp::parse("\"hello\"").as_text() == "hello");
  CHECK(testhelp::parse("[]").get_kind() == jilog::node::kind::list);
  CHECK(testhelp::parse("{}").get_kind() == jilog::node::kind::table);
}

TEST_CASE("reader: numbers under variant A=2") {
  const auto check_int = [](std::string_view in, std::int64_t expected,
                            std::string_view dumped) {
    const auto n = testhelp::parse(in);
    REQUIRE(n.is_number());
    CHECK(n.is_integer());
    CHECK(n.as_integer() == expected);
    CHECK(testhelp::dump_compact(n) == dumped);
  };
  const auto check_real = [](std::string_view in, double expected,
                             std::string_view dumped) {
    const auto n = testhelp::parse(in);
    REQUIRE(n.is_number());
    CHECK_FALSE(n.is_integer());
    CHECK(n.as_double() == expected);
    CHECK(testhelp::dump_compact(n) == dumped);
  };

  check_int("0", 0, "0");
  check_int("-0", 0, "0");
  check_int("123", 123, "123");
  check_int("-123", -123, "-123");
  check_real("0.5", 0.5, "5.0e-1");
  check_real("1e10", 1e10, "1.0e+10");
  check_real("1E-10", 1e-10, "1.0e-10");
  check_real("1e+3", 1000.0, "1.0e+3");
  check_real("2.50e1", 25.0, "2.5e+1");
}

TEST_CASE("reader: integer overflow falls back to real") {
  const auto n = testhelp::parse("9223372036854775808");
  REQUIRE(n.is_number());
  CHECK_FALSE(n.is_integer());
  CHECK(n.as_double() > 9.2e18);
  CHECK(testhelp::dump_compact(n) == "9.223372036854776e+18");
}

TEST_CASE("reader: empty containers and one-element list") {
  const auto empty_list = testhelp::parse("[]");
  CHECK(empty_list.is_list());
  CHECK(empty_list.size() == 0);

  const auto empty_table = testhelp::parse("{}");
  CHECK(empty_table.is_table());
  CHECK(empty_table.size() == 0);

  const auto single = testhelp::parse("[42]");
  REQUIRE(single.is_list());
  CHECK(single.size() == 1);
  CHECK(single[std::size_t{0}].as_integer() == 42);
}

TEST_CASE("reader: all string escapes") {
  const auto n = testhelp::parse(R"("\b\f\n\r\t\"\\\/")");
  const std::string expected = "\b\f\n\r\t\"\\/";
  CHECK(n.as_text() == expected);
  CHECK(n.as_text().size() == 8);
}

TEST_CASE("reader: unicode escapes and surrogate pairs") {
  CHECK(testhelp::parse(R"("\u0041")").as_text() == "A");
  CHECK(testhelp::parse(R"("\uD83D\uDE00")").as_text() ==
        std::string("\xF0\x9F\x98\x80"));

  expect_err(R"("\uDE00\uD83D")", 1, 2,
             "недопустим");                      // обратный порядок суррогатов
  expect_err(R"("\uD83D")", 1, 2, "недопустим"); // одиночный старший суррогат
  expect_err(R"("\uDC00")", 1, 2, "недопустим"); // одиночный младший суррогат
  expect_err(R"("\uD83D\u0041")", 1, 2, "недопустим"); // старший + не младший
  expect_err(R"("\u12")", 1, 2,
             "недопустим"); // обрезанная hex-последовательность
  expect_err(R"("\x41")", 1, 2,
             "недопустим"); // неизвестная escape-последовательность
}

TEST_CASE("reader: NUL escape and LF escape survive round-trip") {
  const auto n = testhelp::parse(R"("a\u0000b\nc")");
  REQUIRE(n.is_text());
  const std::string expected("a\0b\nc", 5);
  CHECK(n.as_text() == expected);

  const std::string dumped = testhelp::dump_compact(n);
  CHECK(dumped == R"("a\u0000b\nc")");
  CHECK(testhelp::parse(dumped) == n);
}

TEST_CASE("reader: max depth default E=96") {
  CHECK(testhelp::parse(nested_lists(95)).is_list());
  CHECK(testhelp::parse(nested_lists(96)).is_list());
  // 97-я '[' превышает лимит по умолчанию; её столбец — 97.
  expect_err(nested_lists(97), 1, 97, "глубина");

  // Заданный лимит применяется к спискам.
  CHECK(testhelp::parse("[[[]]]", 3).is_list());
  expect_err("[[[]]]", 1, 3, "глубина", 2);
}

TEST_CASE("reader: whitespace including CR LF and tabs") {
  const auto n = testhelp::parse("\t\r\n {\r\n \"a\" \t:\r\n 1 \r\n}\r\n");
  REQUIRE(n.is_table());
  CHECK(n["a"].as_integer() == 1);
}

TEST_CASE("reader: syntax errors with coordinates (positives/negatives)") {
  expect_err("", 1, 1, "ожидалось");
  expect_err("{", 1, 2, "ожидался");
  expect_err("[1,", 1, 4, "ожидался");
  expect_err("{\"a\" 1}", 1, 6, "ожидался");
  expect_err("[1,,]", 1, 4, "ожидалось");
  expect_err("{,}", 1, 2, "ожидался");

  // C = 2 разрешает висячие запятые в обоих контейнерах.
  CHECK(testhelp::parse("[1,]").size() == 1);
  CHECK(testhelp::parse("{\"a\":1,}").size() == 1);
  CHECK(testhelp::parse("[1,2,]").size() == 2);
}

TEST_CASE("reader: malformed numbers") {
  expect_err("01", 1, 1, "недопустим");
  expect_err("1.", 1, 1, "недопустим");
  expect_err(".5", 1, 1, "недопустим");
  expect_err("1e", 1, 1, "недопустим");
  expect_err("1e+", 1, 1, "недопустим");
  expect_err("+1", 1, 1, "недопустим");
  expect_err("NaN", 1, 1, "недопустим");
  expect_err("Infinity", 1, 1, "недопустим");
  expect_err("-", 1, 1, "недопустим");
  expect_err("- 1", 1, 1, "недопустим");
}

TEST_CASE("reader: numeric range and underflow") {
  expect_err("1e400", 1, 1, "вне диапазона");
  expect_err("1e309", 1, 1, "вне диапазона");
  expect_err("1.8e308", 1, 1, "вне диапазона");

  const auto under = testhelp::parse("1e-400");
  REQUIRE(under.is_number());
  CHECK_FALSE(under.is_integer());
  CHECK(under.as_double() == 0.0);
  CHECK(testhelp::dump_compact(under) == "0.0");

  const auto neg_under = testhelp::parse("-1e-400");
  REQUIRE(neg_under.is_number());
  CHECK(neg_under.as_double() == 0.0);
  CHECK(testhelp::dump_compact(neg_under) == "0.0");

  const auto max_double = testhelp::parse("1.7976931348623157e308");
  REQUIRE(max_double.is_number());
  CHECK_FALSE(max_double.is_integer());
}

TEST_CASE("reader: UTF-8 validation inside and outside strings") {
  // Корректный многобайтовый символ внутри строки.
  const std::string valid = "\"\xC3\xA9\"";
  CHECK(testhelp::parse(valid).as_text() == std::string("\xC3\xA9"));

  // Обрезанный UTF-8 вне строки.
  std::string outside(1, static_cast<char>(0xC3));
  expect_err(outside, 1, 1, "UTF-8");

  // Неверный байт продолжения вне строки.
  std::string bad_cont;
  bad_cont.push_back(static_cast<char>(0xC3));
  bad_cont.push_back(static_cast<char>(0x28));
  expect_err(bad_cont, 1, 1, "UTF-8");

  // Переусложнённые и закодированные суррогаты — недопустимый UTF-8.
  std::string overlong;
  overlong.push_back(static_cast<char>(0xC0));
  overlong.push_back(static_cast<char>(0xAF));
  expect_err(overlong, 1, 1, "UTF-8");

  std::string encoded_surrogate;
  encoded_surrogate.push_back(static_cast<char>(0xED));
  encoded_surrogate.push_back(static_cast<char>(0xA0));
  encoded_surrogate.push_back(static_cast<char>(0x80));
  expect_err(encoded_surrogate, 1, 1, "UTF-8");

  // Обрезанный UTF-8 внутри строки: кавычка(1), 'a'(2), плохой байт в
  // столбце 3.
  std::string inside;
  inside.push_back('"');
  inside.push_back('a');
  inside.push_back(static_cast<char>(0xC3));
  expect_err(inside, 1, 3, "UTF-8");
}

TEST_CASE("reader: table key defects") {
  expect_err("{\"a\"}", 1, 5, "ожидался");
  expect_err("{\"a\":1:2}", 1, 7, "ожидался");
  expect_err("{a:1}", 1, 2, "недопустим");
  expect_err("{\"a\":}", 1, 6, "ожидалось");
  expect_err("{\"a\":1 \"b\":2}", 1, 8, "ожидался");
  // Вложенный bare key по-прежнему запрещён при C = 2.
  expect_err("{\"a\":{b:1}}", 1, 7, "недопустим");
}

TEST_CASE("reader: trailing garbage on top level") {
  expect_err("null null", 1, 6, "ожидался");
  expect_err("1 2", 1, 3, "ожидался");
  expect_err("[] []", 1, 4, "ожидался");
  expect_err("truex", 1, 5, "недопустим");
  expect_err("\"a\" \"b\"", 1, 5, "ожидался");
}

TEST_CASE("reader: error template and reason keywords") {
  const auto err = testhelp::catch_syntax_error("[1, 2");
  CHECK(testhelp::has_error_prefix(err.message, 1, 6));
  CHECK(err.message.find("ожидался") != std::string::npos);
  CHECK(err.message.find("символ") != std::string::npos);
}

TEST_CASE("reader: duplicate keys B=0 last occurrence wins") {
  const auto n = testhelp::parse(R"({"a":1,"a":2,"b":3})");
  CHECK(testhelp::dump_compact(n) == R"({"a":2,"b":3})");

  // Дубликат сохраняет исходную позицию ключа.
  const auto order = testhelp::parse(R"({"a":1,"b":2,"a":3})");
  CHECK(testhelp::dump_compact(order) == R"({"a":3,"b":2})");

  const auto nested = testhelp::parse(R"({"a":{"x":1,"x":2}})");
  CHECK(testhelp::dump_compact(nested) == R"({"a":{"x":2}})");

  const auto changed_type = testhelp::parse(R"({"a":1,"a":"x"})");
  CHECK(testhelp::dump_compact(changed_type) == R"({"a":"x"})");
}

TEST_CASE("misinterpretation 1: numbers are not always double (A=2)") {
  const auto i = testhelp::parse("25");
  REQUIRE(i.is_number());
  CHECK(i.is_integer());
  CHECK(testhelp::dump_compact(i) == "25");

  const auto r = testhelp::parse("25.0");
  REQUIRE(r.is_number());
  CHECK_FALSE(r.is_integer());
  CHECK(testhelp::dump_compact(r) == "2.5e+1");

  const auto e = testhelp::parse("2.5e+1");
  CHECK_FALSE(e.is_integer());
  CHECK(testhelp::dump_compact(e) == "2.5e+1");
}

TEST_CASE("misinterpretation 2: -0 is integer zero for A=2") {
  const auto n = testhelp::parse("-0");
  REQUIRE(n.is_number());
  CHECK(n.is_integer());
  CHECK(n.as_integer() == 0);
  CHECK(testhelp::dump_compact(n) == "0");

  const auto neg_real_zero = testhelp::parse("-0.0");
  REQUIRE(neg_real_zero.is_number());
  CHECK_FALSE(neg_real_zero.is_integer());
  CHECK(testhelp::dump_compact(neg_real_zero) == "-0.0");
}

TEST_CASE("misinterpretation 3: columns count code points, not bytes") {
  // "é" — два байта UTF-8, но одна кодовая позиция. Лишний '1' находится в
  // столбце 5.
  const std::string input = "\"\xC3\xA9\" 1";
  expect_err(input, 1, 5, "ожидался");

  // Сырой управляющий символ после многобайтового: кавычка(1), é(2), ctrl(3).
  std::string ctrl = "\"\xC3\xA9";
  ctrl.push_back('\x01');
  ctrl.push_back('"');
  expect_err(ctrl, 1, 3, "недопустим");
}

TEST_CASE("misinterpretation 4: exponents and zeros are normalized") {
  CHECK(testhelp::dump_compact(testhelp::parse("2.50e1")) == "2.5e+1");
  CHECK(testhelp::dump_compact(testhelp::parse("1.500e2")) == "1.5e+2");
  CHECK(testhelp::dump_compact(testhelp::parse("1e+0")) == "1.0");
  CHECK(testhelp::dump_compact(testhelp::parse("1e0")) == "1.0");
  CHECK(testhelp::dump_compact(testhelp::parse("0.500")) == "5.0e-1");
}

TEST_CASE("misinterpretation 5: keys are not sorted on output") {
  CHECK(testhelp::dump_compact(testhelp::parse(R"({"b":1,"a":2})")) ==
        R"({"b":1,"a":2})");
}

TEST_CASE("misinterpretation 6: escaped slash is not preserved") {
  CHECK(testhelp::dump_compact(testhelp::parse(R"("a\/b")")) == "\"a/b\"");
}

TEST_CASE("misinterpretation 7: lone surrogate is an error") {
  expect_err(R"("x\uD83D")", 1, 3, "недопустим");
}

TEST_CASE("misinterpretation 8: overflow is an error, not 0/inf") {
  expect_err("1e400", 1, 1, "вне диапазона");
}

TEST_CASE("misinterpretation 9: comments are not allowed with C=2") {
  // Висячая запятая разрешена (C = 2).
  CHECK(testhelp::parse("[1,2,]").size() == 2);
  CHECK(testhelp::parse("{\"a\":1,}").size() == 1);
  // Комментарии запрещены; недопустимый символ — '/'.
  expect_err("[1,//x\n2]", 1, 4, "недопустим");
  expect_err("{\"a\":1,//x\n}", 1, 8, "недопустим");
}

TEST_CASE("misinterpretation 10: max depth also applies to tables") {
  expect_err(R"({"a":{}})", 1, 6, "глубина", 1);
  CHECK(testhelp::parse(R"({"a":{}})", 2).is_table());
  expect_err(R"({"a":{"b":{}}})", 1, 11, "глубина", 2);
}
