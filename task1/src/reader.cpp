#include "jilog/reader.hpp"

#include "jilog/error.hpp"

#include <cerrno>
#include <charconv>
#include <cmath>
#include <cstdlib>
#include <iterator>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>

namespace jilog {
namespace {

// ---------------------------------------------------------------------------
// UTF-8 курсор со строкой/столбцом с 1 в кодовых позициях (§4.2 спеки).
// CR не сдвигает столбец; LF начинает новую строку.
// ---------------------------------------------------------------------------
class cursor {
public:
  explicit cursor(std::string_view text) : text_(text) {
  }

  struct decoded {
    char32_t cp;
    std::size_t length;
  };

  bool eof() const noexcept {
    return byte_ == text_.size();
  }
  position pos() const noexcept {
    return {line_, column_};
  }
  std::string_view remaining() const noexcept {
    return text_.substr(byte_);
  }

  decoded peek() const {
    const auto* bytes = reinterpret_cast<const unsigned char*>(text_.data());
    const std::size_t size = text_.size();
    const unsigned char b0 = bytes[byte_];
    auto fail = [&]() {
      return syntax_error(pos(), "недопустима последовательность UTF-8");
    };

    if (b0 < 0x80) {
      return {static_cast<char32_t>(b0), 1};
    }

    std::size_t length = 0;
    char32_t cp = 0;
    unsigned char lo = 0x80;
    unsigned char hi = 0xBF;

    if (b0 >= 0xC2 && b0 <= 0xDF) {
      length = 2;
      cp = static_cast<char32_t>(b0 & 0x1F);
    } else if (b0 >= 0xE0 && b0 <= 0xEF) {
      length = 3;
      cp = static_cast<char32_t>(b0 & 0x0F);
      if (b0 == 0xE0) {
        lo = 0xA0;
      } else if (b0 == 0xED) {
        hi = 0x9F;
      }
    } else if (b0 >= 0xF0 && b0 <= 0xF4) {
      length = 4;
      cp = static_cast<char32_t>(b0 & 0x07);
      if (b0 == 0xF0) {
        lo = 0x90;
      } else if (b0 == 0xF4) {
        hi = 0x8F;
      }
    } else {
      throw fail();
    }

    if (byte_ + length > size) {
      throw fail();
    }
    for (std::size_t i = 1; i < length; ++i) {
      const unsigned char b = bytes[byte_ + i];
      if (i == 1) {
        if (b < lo || b > hi) {
          throw fail();
        }
      } else if (b < 0x80 || b > 0xBF) {
        throw fail();
      }
      cp = (cp << 6) | static_cast<char32_t>(b & 0x3F);
    }
    return {cp, length};
  }

  decoded next() {
    const decoded d = peek();
    byte_ += d.length;
    if (d.cp == '\r') {
      // CR не сдвигает столбец.
    } else if (d.cp == '\n') {
      ++line_;
      column_ = 1;
    } else {
      ++column_;
    }
    return d;
  }

private:
  std::string_view text_;
  std::size_t byte_ = 0;
  std::size_t line_ = 1;
  std::size_t column_ = 1;
};

// ---------------------------------------------------------------------------
// Лексер
// ---------------------------------------------------------------------------
enum class token_kind {
  eof,
  lbrace,
  rbrace,
  lbracket,
  rbracket,
  colon,
  comma,
  kw_null,
  kw_true,
  kw_false,
  number,
  string
};

struct token {
  token_kind kind = token_kind::eof;
  position pos{};
  std::string text;
};

bool is_digit(char32_t c) {
  return c >= U'0' && c <= U'9';
}

int hex_value(char32_t c) {
  if (c >= U'0' && c <= U'9') {
    return static_cast<int>(c - U'0');
  }
  if (c >= U'a' && c <= U'f') {
    return static_cast<int>(c - U'a') + 10;
  }
  if (c >= U'A' && c <= U'F') {
    return static_cast<int>(c - U'A') + 10;
  }
  return -1;
}

void append_utf8(std::string& out, char32_t cp) {
  if (cp < 0x80) {
    out.push_back(static_cast<char>(cp));
  } else if (cp < 0x800) {
    out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
    out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
  } else if (cp < 0x10000) {
    out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
    out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
    out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
  } else {
    out.push_back(static_cast<char>(0xF0 | (cp >> 18)));
    out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
    out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
    out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
  }
}

class lexer {
public:
  explicit lexer(std::string_view text) : cur_(text) {
  }

  token next() {
    skip_whitespace();
    if (cur_.eof()) {
      return {token_kind::eof, cur_.pos(), {}};
    }
    const position p = cur_.pos();
    const char32_t cp = cur_.peek().cp;

    switch (cp) {
    case U'{':
      cur_.next();
      return {token_kind::lbrace, p, {}};
    case U'}':
      cur_.next();
      return {token_kind::rbrace, p, {}};
    case U'[':
      cur_.next();
      return {token_kind::lbracket, p, {}};
    case U']':
      cur_.next();
      return {token_kind::rbracket, p, {}};
    case U':':
      cur_.next();
      return {token_kind::colon, p, {}};
    case U',':
      cur_.next();
      return {token_kind::comma, p, {}};
    case U'"':
      return lex_string(p);
    case U'-':
      return lex_number(p);
    case U't':
      return lex_keyword(p, "true", token_kind::kw_true);
    case U'f':
      return lex_keyword(p, "false", token_kind::kw_false);
    case U'n':
      return lex_keyword(p, "null", token_kind::kw_null);
    default:
      break;
    }

    if (cp >= U'0' && cp <= U'9') {
      return lex_number(p);
    }
    if (cp >= 0x80) {
      throw syntax_error(p, "недопустим символ вне строки");
    }
    throw syntax_error(p, "недопустим символ");
  }

private:
  void skip_whitespace() {
    while (!cur_.eof()) {
      const char32_t cp = cur_.peek().cp;
      if (cp == U' ' || cp == U'\t' || cp == U'\r' || cp == U'\n') {
        cur_.next();
      } else {
        break;
      }
    }
  }

  token lex_keyword(position p, std::string_view literal, token_kind kind) {
    if (!cur_.remaining().starts_with(literal)) {
      throw syntax_error(p, "недопустим литерал");
    }
    for (std::size_t i = 0; i < literal.size(); ++i) {
      cur_.next();
    }
    return {kind, p, {}};
  }

  char32_t read_hex4(position esc_pos) {
    char32_t value = 0;
    for (int i = 0; i < 4; ++i) {
      if (cur_.eof()) {
        throw syntax_error(cur_.pos(),
                           "недопустим обрыв escape-последовательности");
      }
      const char32_t c = cur_.peek().cp;
      const int h = hex_value(c);
      if (h < 0) {
        throw syntax_error(esc_pos,
                           "недопустима escape-последовательность \\uXXXX");
      }
      value = value * 16 + static_cast<char32_t>(h);
      cur_.next();
    }
    return value;
  }

  void lex_escape(std::string& out) {
    const position esc_pos = cur_.pos();
    cur_.next(); // обратный слэш
    if (cur_.eof()) {
      throw syntax_error(cur_.pos(),
                         "недопустим обрыв escape-последовательности");
    }
    const char32_t cp = cur_.peek().cp;
    switch (cp) {
    case U'"':
      out.push_back('"');
      cur_.next();
      return;
    case U'\\':
      out.push_back('\\');
      cur_.next();
      return;
    case U'/':
      out.push_back('/');
      cur_.next();
      return;
    case U'b':
      out.push_back('\b');
      cur_.next();
      return;
    case U'f':
      out.push_back('\f');
      cur_.next();
      return;
    case U'n':
      out.push_back('\n');
      cur_.next();
      return;
    case U'r':
      out.push_back('\r');
      cur_.next();
      return;
    case U't':
      out.push_back('\t');
      cur_.next();
      return;
    case U'u': {
      cur_.next(); // символ 'u'
      const char32_t v = read_hex4(esc_pos);
      if (v >= 0xD800 && v <= 0xDBFF) {
        if (!cur_.remaining().starts_with("\\u")) {
          throw syntax_error(esc_pos, "недопустим одиночный суррогат");
        }
        const position second_pos = cur_.pos();
        cur_.next(); // обратный слэш
        cur_.next(); // символ 'u'
        const char32_t low = read_hex4(second_pos);
        if (low < 0xDC00 || low > 0xDFFF) {
          throw syntax_error(esc_pos, "недопустима суррогатная пара");
        }
        const char32_t combined =
            0x10000 + ((v - 0xD800) << 10) + (low - 0xDC00);
        append_utf8(out, combined);
        return;
      }
      if (v >= 0xDC00 && v <= 0xDFFF) {
        throw syntax_error(esc_pos, "недопустим одиночный суррогат");
      }
      append_utf8(out, v);
      return;
    }
    default:
      throw syntax_error(esc_pos, "недопустим escape-символ");
    }
  }

  token lex_string(position start) {
    cur_.next(); // открывающая кавычка
    std::string out;
    while (true) {
      if (cur_.eof()) {
        throw syntax_error(cur_.pos(), "недопустим обрыв строки");
      }
      const char32_t cp = cur_.peek().cp;
      if (cp == U'"') {
        cur_.next();
        return {token_kind::string, start, std::move(out)};
      }
      if (cp == U'\\') {
        lex_escape(out);
        continue;
      }
      if (cp <= 0x1F) {
        throw syntax_error(cur_.pos(),
                           "недопустим управляющий символ в строке");
      }
      const cursor::decoded d = cur_.peek();
      out.append(cur_.remaining().substr(0, d.length));
      cur_.next();
    }
  }

  token lex_number(position start) {
    std::string raw;
    auto peek = [&]() -> char32_t {
      return cur_.eof() ? U'\0' : cur_.peek().cp;
    };
    auto take = [&]() {
      const char32_t c = cur_.next().cp;
      raw.push_back(static_cast<char>(c));
    };

    if (peek() == U'-') {
      take();
    }
    if (cur_.eof() || !is_digit(peek())) {
      throw syntax_error(start, "недопустим числовой литерал");
    }
    if (peek() == U'0') {
      take();
      if (!cur_.eof() && is_digit(peek())) {
        throw syntax_error(start, "недопустим ведущий ноль в числе");
      }
    } else {
      while (!cur_.eof() && is_digit(peek())) {
        take();
      }
    }
    if (!cur_.eof() && peek() == U'.') {
      take();
      if (cur_.eof() || !is_digit(peek())) {
        throw syntax_error(start, "недопустим числовой литерал");
      }
      while (!cur_.eof() && is_digit(peek())) {
        take();
      }
    }
    if (!cur_.eof() && (peek() == U'e' || peek() == U'E')) {
      take();
      if (!cur_.eof() && (peek() == U'+' || peek() == U'-')) {
        take();
      }
      if (cur_.eof() || !is_digit(peek())) {
        throw syntax_error(start, "недопустим числовой литерал");
      }
      while (!cur_.eof() && is_digit(peek())) {
        take();
      }
    }
    return {token_kind::number, start, std::move(raw)};
  }

  cursor cur_;
};

// ---------------------------------------------------------------------------
// Парсер
// ---------------------------------------------------------------------------
node parse_number(const token& t) {
  const bool integer_literal = t.text.find('.') == std::string::npos &&
                               t.text.find('e') == std::string::npos &&
                               t.text.find('E') == std::string::npos;
  if (integer_literal) {
    std::int64_t value = 0;
    const char* begin = t.text.data();
    const char* end = begin + t.text.size();
    const auto res = std::from_chars(begin, end, value);
    if (res.ec == std::errc{} && res.ptr == end) {
      return node(value);
    }
    // Переполнение int64: трактуем литерал как вещественное (A = 2).
  }

  std::string copy = t.text;
  errno = 0;
  char* parsed_end = nullptr;
  const double value = std::strtod(copy.c_str(), &parsed_end);
  if (parsed_end != copy.c_str() + copy.size()) {
    throw syntax_error(t.pos, "недопустим числовой литерал");
  }
  if (std::isinf(value)) {
    throw syntax_error(t.pos, "недопустимо число вне диапазона double");
  }
  if ((errno == ERANGE && value == 0.0) ||
      (value != 0.0 && std::fabs(value) < 2.2e-308)) {
    return node(0.0);
  }
  return node(value);
}

class parser {
public:
  parser(std::string_view text, std::size_t max_depth)
      : lex_(text), max_depth_(max_depth) {
  }

  node parse_document() {
    token first = lex_.next();
    if (first.kind == token_kind::eof) {
      throw syntax_error(first.pos, "ожидалось значение");
    }
    node result = parse_value(std::move(first), 1);
    token extra = lex_.next();
    if (extra.kind != token_kind::eof) {
      throw syntax_error(extra.pos, "ожидался конец файла");
    }
    return result;
  }

private:
  node parse_value(token t, std::size_t level) {
    switch (t.kind) {
    case token_kind::kw_null:
      return node();
    case token_kind::kw_true:
      return node(true);
    case token_kind::kw_false:
      return node(false);
    case token_kind::number:
      return parse_number(t);
    case token_kind::string:
      return node(std::move(t.text));
    case token_kind::lbracket:
      return parse_list(t.pos, level);
    case token_kind::lbrace:
      return parse_table(t.pos, level);
    default:
      throw syntax_error(t.pos, "ожидалось значение");
    }
  }

  node parse_list(position open_pos, std::size_t level) {
    if (level > max_depth_) {
      throw syntax_error(open_pos, "недопустима глубина вложения");
    }
    node list = node::make_list();
    token t = lex_.next();
    if (t.kind == token_kind::rbracket) {
      return list;
    }
    while (true) {
      if (t.kind == token_kind::eof) {
        throw syntax_error(t.pos, "ожидался элемент списка или ']'");
      }
      list.append(parse_value(std::move(t), level + 1));

      token sep = lex_.next();
      if (sep.kind == token_kind::rbracket) {
        break;
      }
      if (sep.kind == token_kind::comma) {
        token next_item = lex_.next();
        if (next_item.kind == token_kind::rbracket) {
          break; // висячая запятая, C = 2
        }
        t = std::move(next_item);
        continue;
      }
      if (sep.kind == token_kind::eof) {
        throw syntax_error(sep.pos, "ожидался символ ']'");
      }
      throw syntax_error(sep.pos, "ожидался символ ',' или ']'");
    }
    return list;
  }

  node parse_table(position open_pos, std::size_t level) {
    if (level > max_depth_) {
      throw syntax_error(open_pos, "недопустима глубина вложения");
    }
    node table = node::make_table();
    token t = lex_.next();
    if (t.kind == token_kind::rbrace) {
      return table;
    }
    while (true) {
      if (t.kind == token_kind::eof) {
        throw syntax_error(t.pos, "ожидался ключ таблицы или '}'");
      }
      if (t.kind != token_kind::string) {
        throw syntax_error(t.pos, "ожидался ключ таблицы (строка)");
      }
      token key_token = std::move(t);
      token colon = lex_.next();
      if (colon.kind != token_kind::colon) {
        throw syntax_error(colon.pos, "ожидался символ ':' после ключа");
      }
      token value_start = lex_.next();
      node value = parse_value(std::move(value_start), level + 1);
      table.set(std::move(key_token.text), std::move(value)); // B = 0

      token sep = lex_.next();
      if (sep.kind == token_kind::rbrace) {
        break;
      }
      if (sep.kind == token_kind::comma) {
        token next_key = lex_.next();
        if (next_key.kind == token_kind::rbrace) {
          break; // висячая запятая, C = 2
        }
        t = std::move(next_key);
        continue;
      }
      if (sep.kind == token_kind::eof) {
        throw syntax_error(sep.pos, "ожидался символ '}'");
      }
      throw syntax_error(sep.pos, "ожидался символ ',' или '}'");
    }
    return table;
  }

  lexer lex_;
  std::size_t max_depth_;
};

} // namespace

reader::reader() : opts_(options{}) {
}

reader::reader(options opts) : opts_(opts) {
}

node reader::parse(std::string_view text) {
  parser p(text, opts_.max_depth);
  return p.parse_document();
}

node reader::parse_stream(std::istream& in) {
  std::string text((std::istreambuf_iterator<char>(in)),
                   std::istreambuf_iterator<char>());
  return parse(text);
}

} // namespace jilog
