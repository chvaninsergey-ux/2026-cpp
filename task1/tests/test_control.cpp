#include "doctest.h"
#include "test_helpers.hpp"

#include <string>

namespace {
// Контрольный документ 1, вариант 8 (A=2, B=0, C=2, D=1).
const char* const kd1 =
    "{\n"
    "  \"sensor\" : \"t-04\" ,\n"
    "  \"readings\" : [ 1 , 2.50e1 , -0 ] ,\n"
    "  \"meta\" : { \"unit\" : \"\\u00b0C\" , \"unit\" : \"\\u00b0K\" } ,\n"
    "  \"ok\" : true\n"
    "}";

const char* const kd2 = "[\n"
                        "  1, 2, // три\n"
                        "]";
} // namespace

TEST_CASE("control_doc_1: exact pretty output for variant 8") {
  const jilog::node n = testhelp::parse(kd1);

  const std::string expected = "{\n"
                               "  \"sensor\": \"t-04\",\n"
                               "  \"readings\": [\n"
                               "    1,\n"
                               "    2.5e+1,\n"
                               "    0\n"
                               "  ],\n"
                               "  \"meta\": {\n"
                               "    \"unit\": \"\\u00b0K\"\n"
                               "  },\n"
                               "  \"ok\": true\n"
                               "}\n";

  CHECK(testhelp::dump_pretty(n) == expected);

  // Побеждает последний дубликат (B=0), ключ остаётся на позиции первого
  // вставления.
  REQUIRE(n.is_table());
  CHECK(n.size() == 4);
  CHECK(n.key_at(0) == "sensor");
  CHECK(n.key_at(1) == "readings");
  CHECK(n.key_at(2) == "meta");
  CHECK(n.key_at(3) == "ok");
  CHECK(n["meta"].size() == 1);
  // Разобранное значение — знак градуса + K: UTF-8 C2 B0 4B.
  CHECK(n["meta"]["unit"].as_text() == std::string("\xC2\xB0K"));
}

TEST_CASE("control_doc_2: comment is rejected at line 2 column 9 (C=2)") {
  const auto err = testhelp::catch_syntax_error(kd2);
  CHECK(err.line == 2);
  CHECK(err.column == 9);
  CHECK(testhelp::has_error_prefix(err.message, 2, 9));
  CHECK(err.message.find("недопустим") != std::string::npos);
}
