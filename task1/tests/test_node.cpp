#include "doctest.h"
#include "jilog/node.hpp"
#include "test_helpers.hpp"

#include <cstdint>
#include <stdexcept>
#include <string>
#include <utility>

using jilog::node;

TEST_CASE("node: six kinds and scalar access") {
  CHECK(node().get_kind() == node::kind::blank);
  CHECK(node(true).get_kind() == node::kind::flag);
  CHECK(node(true).as_flag() == true);
  CHECK(node(false).as_flag() == false);
  CHECK(node(static_cast<std::int64_t>(7)).is_integer());
  CHECK(node(static_cast<std::int64_t>(7)).as_integer() == 7);
  CHECK(node(1.5).is_number());
  CHECK(node(1.5).as_double() == 1.5);
  CHECK(node("abc").as_text() == "abc");
  CHECK(node::make_list().is_list());
  CHECK(node::make_table().is_table());
}

TEST_CASE("node: deep copy does not share state") {
  node original = node::make_list();
  node inner = node::make_table();
  inner.set("a", node(static_cast<std::int64_t>(1)));
  original.append(inner);

  node copy = original;
  CHECK(copy == original);
  copy[0]["a"] = node(static_cast<std::int64_t>(99));
  CHECK(original[0]["a"].as_integer() == 1);
  CHECK(copy[0]["a"].as_integer() == 99);
  CHECK(copy != original);

  copy.append(node("extra"));
  CHECK(original.size() == 1);
  CHECK(copy.size() == 2);

  node copy_constructed(original);
  CHECK(copy_constructed == original);
}

TEST_CASE("node: move leaves source blank and valid") {
  node source = node::make_table();
  source.set("k", node(true));

  node moved(std::move(source));
  CHECK(moved.is_table());
  CHECK(moved.contains("k"));
  CHECK(moved["k"].as_flag() == true);
  CHECK(source.get_kind() == node::kind::blank);
  CHECK(source.is_blank());

  // A moved-from node is a valid blank node.
  source = node(static_cast<std::int64_t>(5));
  CHECK(source.is_integer());
  CHECK(source.as_integer() == 5);

  node target;
  target = std::move(moved);
  CHECK(target.is_table());
  CHECK(moved.is_blank());

  // Self move-assignment must not damage the node.
  node& alias = target;
  target = std::move(alias);
  CHECK(target.is_table());
  CHECK(target.contains("k"));
}

TEST_CASE("node: typed access and indexing errors") {
  const node number = node(static_cast<std::int64_t>(5));
  CHECK_THROWS_AS(number.as_flag(), jilog::type_error);
  CHECK_THROWS_AS(number.as_text(), jilog::type_error);
  CHECK_THROWS_AS(number[std::size_t{0}], jilog::type_error);
  CHECK_THROWS_AS(number[std::string("x")], jilog::type_error);

  const node real = node(1.5);
  CHECK_THROWS_AS(real.as_integer(), jilog::type_error);
  CHECK_THROWS_AS(real.as_flag(), jilog::type_error);

  const node text = node("abc");
  CHECK_THROWS_AS(text.as_double(), jilog::type_error);

  node list = node::make_list();
  list.append(node(static_cast<std::int64_t>(10)));
  CHECK(list[std::size_t{0}].as_integer() == 10);
  CHECK_THROWS_AS(list[std::size_t{1}], std::out_of_range);

  node table = node::make_table();
  table.set("a", node(static_cast<std::int64_t>(1)));
  CHECK(table["a"].as_integer() == 1);
  CHECK_THROWS_AS(table["b"], std::out_of_range);
  CHECK(table.find("missing") == nullptr);
  CHECK(table.contains("a"));
}

TEST_CASE("node: deep equality and table order") {
  CHECK(node() == node());
  CHECK(node(true) == node(true));
  CHECK(node(true) != node(false));
  CHECK(node(static_cast<std::int64_t>(1)) != node(1.0));
  CHECK(node("a") != node("b"));

  node list_a = node::make_list();
  list_a.append(node(static_cast<std::int64_t>(1)));
  list_a.append(node("x"));
  node list_b = node::make_list();
  list_b.append(node(static_cast<std::int64_t>(1)));
  list_b.append(node("x"));
  CHECK(list_a == list_b);
  list_b[std::size_t{1}] = node("y");
  CHECK(list_a != list_b);

  node t1 = node::make_table();
  t1.set("a", node(static_cast<std::int64_t>(1)));
  t1.set("b", node(static_cast<std::int64_t>(2)));
  node t2 = node::make_table();
  t2.set("b", node(static_cast<std::int64_t>(2)));
  t2.set("a", node(static_cast<std::int64_t>(1)));
  CHECK(t1 == t1);
  CHECK(t1 != t2); // insertion order is significant

  node t3 = node::make_table();
  t3.set("a", node(static_cast<std::int64_t>(1)));
  t3.set("b", node(static_cast<std::int64_t>(2)));
  CHECK(t1 == t3);
}

TEST_CASE("node: table lookup on 100000 keys (C5)") {
  node table = node::make_table();
  constexpr std::size_t count = 100000;
  for (std::size_t i = 0; i < count; ++i) {
    table.set("k" + std::to_string(i), node(static_cast<std::int64_t>(i)));
  }
  CHECK(table.size() == count);
  CHECK(table.key_at(0) == "k0");
  CHECK(table.key_at(count - 1) == "k99999");
  CHECK(table.find("k0") != nullptr);
  CHECK(table.find("k0")->as_integer() == 0);
  CHECK(table.find("k54321") != nullptr);
  CHECK(table.find("k54321")->as_integer() == 54321);
  CHECK(table.find("k99999") != nullptr);
  CHECK(table.find("k99999")->as_integer() == 99999);
  CHECK(table.find("missing") == nullptr);

  // Last-wins update does not duplicate the key or change its position.
  table.set("k50000", node(static_cast<std::int64_t>(-1)));
  CHECK(table.size() == count);
  CHECK(table["k50000"].as_integer() == -1);
  CHECK(table.key_at(50000) == "k50000");
}
