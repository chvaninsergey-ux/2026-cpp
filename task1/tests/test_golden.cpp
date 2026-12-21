#include "doctest.h"
#include "test_helpers.hpp"

#include <string>

TEST_CASE("golden g1: null") {
  CHECK(testhelp::dump_compact(testhelp::parse("null")) == "null");
}

TEST_CASE("golden g2: true") {
  CHECK(testhelp::dump_compact(testhelp::parse("true")) == "true");
}

TEST_CASE("golden g3: empty containers") {
  CHECK(testhelp::dump_compact(testhelp::parse("[]")) == "[]");
  CHECK(testhelp::dump_compact(testhelp::parse("{}")) == "{}");
}

TEST_CASE("golden g4: nested compact and pretty") {
  const auto n = testhelp::parse(R"({"a":[1,2],"b":null})");
  CHECK(testhelp::dump_compact(n) == R"({"a":[1,2],"b":null})");

  const std::string expected = "{\n"
                               "  \"a\": [\n"
                               "    1,\n"
                               "    2\n"
                               "  ],\n"
                               "  \"b\": null\n"
                               "}\n";
  CHECK(testhelp::dump_pretty(n) == expected);
}

TEST_CASE("golden g5: newline and backslash escapes") {
  const auto n = testhelp::parse(R"("A\n\\")");
  CHECK(n.as_text() == std::string("A\n\\"));
  CHECK(testhelp::dump_compact(n) == R"("A\n\\")");
}

TEST_CASE("golden g6: slash is not escaped") {
  const auto n = testhelp::parse(R"("\/")");
  REQUIRE(n.is_text());
  CHECK(n.as_text() == "/");
  CHECK(testhelp::dump_compact(n) == R"("/")");
}

TEST_CASE("golden g7: negative integer") {
  const auto n = testhelp::parse("-12");
  REQUIRE(n.is_integer());
  CHECK(n.as_integer() == -12);
  CHECK(testhelp::dump_compact(n) == "-12");
}
