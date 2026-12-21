#include "jilog/writer.hpp"

#include "jilog/error.hpp"

#include <charconv>
#include <cmath>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>

namespace jilog {
namespace {

void append_hex4(std::string& out, unsigned value) {
  static constexpr char digits[] = "0123456789abcdef";
  out += "\\u";
  out.push_back(digits[(value >> 12) & 0xF]);
  out.push_back(digits[(value >> 8) & 0xF]);
  out.push_back(digits[(value >> 4) & 0xF]);
  out.push_back(digits[value & 0xF]);
}

void append_escaped_codepoint(std::string& out, char32_t cp) {
  switch (cp) {
  case U'"':
    out += "\\\"";
    return;
  case U'\\':
    out += "\\\\";
    return;
  case 0x08:
    out += "\\b";
    return;
  case 0x0C:
    out += "\\f";
    return;
  case 0x0A:
    out += "\\n";
    return;
  case 0x0D:
    out += "\\r";
    return;
  case 0x09:
    out += "\\t";
    return;
  default:
    break;
  }
  if (cp < 0x20) {
    append_hex4(out, static_cast<unsigned>(cp));
    return;
  }
  if (cp < 0x7F) {
    out.push_back(static_cast<char>(cp));
    return;
  }
  // D = 1: каждая кодовая точка >= U+007F экранируется.
  if (cp <= 0xFFFF) {
    append_hex4(out, static_cast<unsigned>(cp));
  } else {
    const unsigned u = static_cast<unsigned>(cp) - 0x10000;
    append_hex4(out, 0xD800 + (u >> 10));
    append_hex4(out, 0xDC00 + (u & 0x3FF));
  }
}

// Декодирует одну кодовую точку UTF-8 из s начиная с индекса i. Некорректные
// байты заменяются на U+FFFD, чтобы writer не читал за границы.
char32_t decode_utf8(std::string_view s, std::size_t& i) {
  const auto* bytes = reinterpret_cast<const unsigned char*>(s.data());
  const unsigned char b0 = bytes[i];
  if (b0 < 0x80) {
    ++i;
    return b0;
  }
  std::size_t len = 0;
  char32_t cp = 0;
  if (b0 >= 0xC2 && b0 <= 0xDF) {
    len = 2;
    cp = b0 & 0x1F;
  } else if (b0 >= 0xE0 && b0 <= 0xEF) {
    len = 3;
    cp = b0 & 0x0F;
  } else if (b0 >= 0xF0 && b0 <= 0xF4) {
    len = 4;
    cp = b0 & 0x07;
  } else {
    ++i;
    return 0xFFFD;
  }
  if (i + len > s.size()) {
    ++i;
    return 0xFFFD;
  }
  for (std::size_t k = 1; k < len; ++k) {
    const unsigned char b = bytes[i + k];
    if ((b & 0xC0) != 0x80) {
      ++i;
      return 0xFFFD;
    }
    cp = (cp << 6) | static_cast<char32_t>(b & 0x3F);
  }
  i += len;
  return cp;
}

std::string quote_string(std::string_view s) {
  std::string out;
  out.reserve(s.size() + 2);
  out.push_back('"');
  std::size_t i = 0;
  while (i < s.size()) {
    const char32_t cp = decode_utf8(s, i);
    append_escaped_codepoint(out, cp);
  }
  out.push_back('"');
  return out;
}

std::string format_real(double x) {
  if (!std::isfinite(x)) {
    throw type_error("writer: cannot write non-finite number");
  }
  if (x == 0.0) {
    return std::signbit(x) ? "-0.0" : "0.0";
  }
  char buf[64];
  const auto res =
      std::to_chars(buf, buf + sizeof(buf), x, std::chars_format::scientific);
  if (res.ec != std::errc{}) {
    throw type_error("writer: cannot format number");
  }
  std::string s(buf, res.ptr);
  const std::size_t epos = s.find('e');
  if (epos == std::string::npos) {
    throw type_error("writer: unexpected number format");
  }
  std::string mantissa = s.substr(0, epos);
  int exponent = 0;
  const char* exp_begin = s.data() + epos + 1;
  const char* exp_end = s.data() + s.size();
  bool negative_exponent = false;
  if (exp_begin != exp_end && (*exp_begin == '+' || *exp_begin == '-')) {
    negative_exponent = (*exp_begin == '-');
    ++exp_begin;
  }
  const auto exp_res = std::from_chars(exp_begin, exp_end, exponent);
  if (exp_res.ec != std::errc{} || exp_res.ptr != exp_end ||
      exp_begin == exp_end) {
    throw type_error("writer: unexpected number format");
  }
  if (negative_exponent) {
    exponent = -exponent;
  }
  if (mantissa.find('.') == std::string::npos) {
    mantissa += ".0";
  }
  if (exponent == 0) {
    // В канонической форме экспонента e+0 не пишется.
    return mantissa;
  }
  std::string out = std::move(mantissa);
  out.push_back('e');
  out.push_back(exponent > 0 ? '+' : '-');
  out += std::to_string(exponent > 0 ? exponent : -exponent);
  return out;
}

std::string format_number(const node& n) {
  if (n.is_integer()) {
    return std::to_string(n.as_integer());
  }
  return format_real(n.as_double());
}

void write_compact(std::string& out, const node& n) {
  switch (n.get_kind()) {
  case node::kind::blank:
    out += "null";
    return;
  case node::kind::flag:
    out += n.as_flag() ? "true" : "false";
    return;
  case node::kind::number:
    out += format_number(n);
    return;
  case node::kind::text:
    out += quote_string(n.as_text());
    return;
  case node::kind::list: {
    out.push_back('[');
    for (std::size_t i = 0; i < n.size(); ++i) {
      if (i != 0) {
        out.push_back(',');
      }
      write_compact(out, n[i]);
    }
    out.push_back(']');
    return;
  }
  case node::kind::table: {
    out.push_back('{');
    for (std::size_t i = 0; i < n.size(); ++i) {
      if (i != 0) {
        out.push_back(',');
      }
      out += quote_string(n.key_at(i));
      out.push_back(':');
      write_compact(out, *n.find(n.key_at(i)));
    }
    out.push_back('}');
    return;
  }
  }
}

void write_indent(std::string& out, std::size_t level, std::size_t width) {
  out.append(level * width, ' ');
}

void write_pretty(std::string& out, const node& n, std::size_t level,
                  std::size_t width) {
  switch (n.get_kind()) {
  case node::kind::blank:
    out += "null";
    return;
  case node::kind::flag:
    out += n.as_flag() ? "true" : "false";
    return;
  case node::kind::number:
    out += format_number(n);
    return;
  case node::kind::text:
    out += quote_string(n.as_text());
    return;
  case node::kind::list: {
    if (n.size() == 0) {
      out += "[]";
      return;
    }
    out += "[\n";
    for (std::size_t i = 0; i < n.size(); ++i) {
      write_indent(out, level, width);
      write_pretty(out, n[i], level + 1, width);
      if (i + 1 != n.size()) {
        out.push_back(',');
      }
      out.push_back('\n');
    }
    write_indent(out, level - 1, width);
    out.push_back(']');
    return;
  }
  case node::kind::table: {
    if (n.size() == 0) {
      out += "{}";
      return;
    }
    out += "{\n";
    for (std::size_t i = 0; i < n.size(); ++i) {
      write_indent(out, level, width);
      out += quote_string(n.key_at(i));
      out += ": ";
      write_pretty(out, *n.find(n.key_at(i)), level + 1, width);
      if (i + 1 != n.size()) {
        out.push_back(',');
      }
      out.push_back('\n');
    }
    write_indent(out, level - 1, width);
    out.push_back('}');
    return;
  }
  }
}

} // namespace

writer::writer() : opts_(options{}) {
}

writer::writer(options opts) : opts_(opts) {
}

std::string writer::dump(const node& n) const {
  std::string out;
  if (opts_.pretty) {
    write_pretty(out, n, 1, opts_.indent);
    out.push_back('\n');
  } else {
    write_compact(out, n);
  }
  return out;
}

std::ostream& operator<<(std::ostream& os, const node& n) {
  os << writer{}.dump(n);
  return os;
}

} // namespace jilog
