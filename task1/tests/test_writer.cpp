#include "doctest.h"
#include "jilog/writer.hpp"
#include "test_helpers.hpp"

#include <cmath>
#include <cstdint>
#include <limits>
#include <sstream>
#include <string>

using jilog::node;

TEST_CASE("writer: pretty layout, indentation and empty containers") {
  CHECK(testhelp::dump_pretty(testhelp::parse("[]")) == "[]\n");
  CHECK(testhelp::dump_pretty(testhelp::parse("{}")) == "{}\n");

  const auto n = testhelp::parse(R"({"a":[],"b":{}})");
  CHECK(testhelp::dump_pretty(n) == "{\n"
                                    "  \"a\": [],\n"
                                    "  \"b\": {}\n"
                                    "}\n");

  const auto nested = testhelp::parse("[[1,2],3]");
  CHECK(testhelp::dump_pretty(nested) == "[\n"
                                         "  [\n"
                                         "    1,\n"
                                         "    2\n"
                                         "  ],\n"
                                         "  3\n"
                                         "]\n");

  jilog::writer::options opts{};
  opts.pretty = true;
  opts.indent = 4;
  const std::string wide =
      jilog::writer(opts).dump(testhelp::parse(R"({"a":1})"));
  CHECK(wide == "{\n    \"a\": 1\n}\n");
}

TEST_CASE("writer: D=1 escapes every code point >= U+007F") {
  std::string value;
  value += '"';
  value += '\\';
  value += '\b';
  value += '\f';
  value += '\n';
  value += '\r';
  value += '\t';
  value.push_back('\x00');
  value.push_back('\x01');
  value.push_back('\x1F');
  value += '~';
  value.push_back('\x7F');
  value += '/';
  value += "\xC2\xB0";         // U+00B0 — знак градуса
  value += "\xC3\xA9";         // U+00E9 — буква é
  value += "\xE2\x82\xAC";     // U+20AC — знак евро
  value += "\xF0\x9F\x98\x80"; // U+1F600 — улыбающийся смайлик
  value += "\xF4\x8F\xBF\xBF"; // U+10FFFF — максимальная кодовая точка

  const node n(value);
  const std::string dumped = testhelp::dump_compact(n);

  const std::string expected =
      "\"\\\"\\\\\\b\\f\\n\\r\\t\\u0000\\u0001\\u001f~\\u007f/"
      "\\u00b0\\u00e9\\u20ac\\ud83d\\ude00\\udbff\\udfff\"";
  CHECK(dumped == expected);
  CHECK(testhelp::parse(dumped) == n);
}

TEST_CASE("writer: A=2 number forms") {
  CHECK(testhelp::dump_compact(node(static_cast<std::int64_t>(25))) == "25");
  CHECK(testhelp::dump_compact(node(25.0)) == "2.5e+1");
  CHECK(testhelp::dump_compact(node(2.5e1)) == "2.5e+1");
  CHECK(testhelp::dump_compact(node(1.0)) == "1.0");
  CHECK(testhelp::dump_compact(node(0.0)) == "0.0");
  CHECK(testhelp::dump_compact(node(-0.0)) == "-0.0");
  CHECK(testhelp::dump_compact(node(0.5)) == "5.0e-1");
  CHECK(testhelp::dump_compact(node(1e10)) == "1.0e+10");
  CHECK(testhelp::dump_compact(node(1e-10)) == "1.0e-10");
  CHECK(testhelp::dump_compact(node(1000.0)) == "1.0e+3");
  CHECK(testhelp::dump_compact(node(-25.0)) == "-2.5e+1");
  CHECK(testhelp::dump_compact(node(1.5)) == "1.5");
  CHECK(testhelp::dump_compact(node(static_cast<std::int64_t>(0))) == "0");
  CHECK(testhelp::dump_compact(node(static_cast<std::int64_t>(-12))) == "-12");

  CHECK(testhelp::dump_compact(testhelp::parse("25")) == "25");
  CHECK(testhelp::dump_compact(testhelp::parse("25.0")) == "2.5e+1");
  CHECK(testhelp::dump_compact(testhelp::parse("2.5e+1")) == "2.5e+1");
}

TEST_CASE("writer: number round-trip preserves numeric type") {
  for (const char* input : {"0", "-0", "25", "25.0", "2.5e+1", "0.5", "1e10",
                            "1e-10", "1e+0", "1.5", "1.7976931348623157e308"}) {
    const node original = testhelp::parse(input);
    const node reparsed = testhelp::parse(testhelp::dump_compact(original));
    CHECK(reparsed == original);
  }
  CHECK(node(25.0) != node(static_cast<std::int64_t>(25)));
}

TEST_CASE("writer: compact and pretty round-trip") {
  const char* documents[] = {
      "null",
      "true",
      "false",
      "42",
      "-12",
      "\"text\"",
      "[]",
      "{}",
      "[1,2,3]",
      R"({"a":1,"b":[true,null,"x"],"c":{"d":2.5e1}})",
      R"({"sensor":"t-04","readings":[1,2.50e1,-0]})",
      "\"\xC3\xA9\"",
  };
  for (const char* document : documents) {
    const node n = testhelp::parse(document);
    const std::string compact = testhelp::dump_compact(n);
    CHECK(testhelp::parse(compact) == n);
    const std::string pretty = testhelp::dump_pretty(n);
    CHECK(testhelp::parse(pretty) == n);
    CHECK(testhelp::dump_compact(testhelp::parse(compact)) == compact);
  }
}

TEST_CASE("writer: does not modify the tree and operator<< is compact") {
  const node n = testhelp::parse(R"({"a":[1,2],"b":{"c":"\u00e9"}})");
  const node before = n;
  (void)testhelp::dump_compact(n);
  (void)testhelp::dump_pretty(n);
  CHECK(n == before);

  std::ostringstream os;
  os << n;
  CHECK(os.str() == testhelp::dump_compact(n));
}

TEST_CASE("writer: non-finite programmatic numbers are rejected") {
  const double inf = std::numeric_limits<double>::infinity();
  CHECK_THROWS_AS(testhelp::dump_compact(node(inf)), jilog::type_error);
}
