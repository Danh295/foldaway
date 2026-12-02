#include "printable.hpp"

#include <cstdint>
#include <optional>

namespace foldaway {
namespace {

constexpr char kHex[] = "0123456789abcdef";

void escape_byte(std::string& out, unsigned char byte) {
  out += "\\x";
  out += kHex[byte >> 4];
  out += kHex[byte & 0xF];
}

// "\u{202e}"
void escape_code_point(std::string& out, std::uint32_t code_point) {
  out += "\\u{";
  bool started = false;
  for (int shift = 20; shift >= 0; shift -= 4) {
    const auto digit = (code_point >> shift) & 0xF;
    if (digit != 0 || started || shift == 0) {
      out += kHex[digit];
      started = true;
    }
  }
  out += "}";
}

// Characters written as more than one byte that still steer a terminal or change how a name reads: the C1 controls
// (U+0080 to U+009F, which some terminals obey like ESC), the bidirectional controls and marks (U+202A to U+202E,
// U+2066 to U+2069, U+200E, U+200F and U+061C, which can make "invoice\u{202e}fdp.exe" show as "invoiceexe.pdf"),
// the line and paragraph separators (U+2028, U+2029, which some terminals show as a line break), and the invisible
// characters that hide text or make two names look alike: the zero-width space, joiners and word joiner (U+200B to
// U+200D, U+2060), the zero-width no-break space (U+FEFF), the deprecated format characters (U+206A to U+206F) and the
// tag characters (U+E0000 to U+E007F).
bool is_wide_control(std::uint32_t code_point) {
  return (code_point >= 0x80 && code_point <= 0x9F) || (code_point >= 0x202A && code_point <= 0x202E) ||
         (code_point >= 0x2066 && code_point <= 0x2069) || code_point == 0x200E || code_point == 0x200F ||
         code_point == 0x061C || code_point == 0x2028 || code_point == 0x2029 ||
         (code_point >= 0x200B && code_point <= 0x200D) || code_point == 0x2060 || code_point == 0xFEFF ||
         (code_point >= 0x206A && code_point <= 0x206F) || (code_point >= 0xE0000 && code_point <= 0xE007F);
}

// One character of more than one byte, decoded.
struct Decoded {
  std::uint32_t code_point = 0;
  std::size_t length = 0;
};

// The UTF-8 character of two to four bytes that starts at text[i], or nothing if none does (ASCII, a stray or
// missing continuation byte, or a sequence cut off by the end).
std::optional<Decoded> decode_at(std::string_view text, std::size_t i) {
  const auto byte = static_cast<unsigned char>(text[i]);
  const std::size_t length = (byte & 0xE0) == 0xC0 ? 2 : (byte & 0xF0) == 0xE0 ? 3 : (byte & 0xF8) == 0xF0 ? 4 : 1;
  if (length == 1 || i + length > text.size()) return std::nullopt;
  std::uint32_t code_point = byte & (length == 2 ? 0x1F : length == 3 ? 0x0F : 0x07);
  for (std::size_t k = 1; k < length; ++k) {
    const auto next = static_cast<unsigned char>(text[i + k]);
    if ((next & 0xC0) != 0x80) return std::nullopt;
    code_point = (code_point << 6) | (next & 0x3F);
  }
  return Decoded{code_point, length};
}

// A character that is shown and kept as it is: valid, wider than ASCII, and none of the characters escaped above.
bool visible_wide(const std::optional<Decoded>& c) { return c && !is_wide_control(c->code_point); }

// The joiners (U+200C, U+200D) belong inside emoji sequences and Persian or Indic spelling, between two visible
// characters wider than ASCII, and are kept there. Anywhere else (beside ASCII, at either end, next to another joiner
// or invisible character, or beside a broken byte) they can only hide something, so they are escaped.
bool joins_visible_characters(std::string_view text, std::size_t i, const Decoded& here) {
  if (here.code_point != 0x200C && here.code_point != 0x200D) return false;
  const std::size_t after = i + here.length;
  if (i == 0 || after >= text.size() || !visible_wide(decode_at(text, after))) return false;
  // The character before: back over up to three continuation bytes to where it starts, and it must end right here.
  std::size_t start = i - 1;
  while (start > 0 && i - start < 4 && (static_cast<unsigned char>(text[start]) & 0xC0) == 0x80) --start;
  const std::optional<Decoded> before = decode_at(text, start);
  return visible_wide(before) && start + before->length == i;
}

}  // namespace

std::string printable(std::string_view text) {
  std::string out;
  out.reserve(text.size());
  for (std::size_t i = 0; i < text.size(); ++i) {
    const auto byte = static_cast<unsigned char>(text[i]);
    if (byte < 0x20 || byte == 0x7F) {
      switch (byte) {
        case '\n': out += "\\n"; break;
        case '\r': out += "\\r"; break;
        case '\t': out += "\\t"; break;
        default: escape_byte(out, byte);
      }
      continue;
    }
    if (byte == '\\') {
      out += "\\\\";
      continue;
    }
    if (byte < 0x80) {
      out += text[i];
      continue;
    }
    // A UTF-8 sequence of two, three or four bytes is decoded to see whether it is one of the characters above;
    // anything else, valid or not, is kept byte for byte.
    const std::optional<Decoded> here = decode_at(text, i);
    if (here && is_wide_control(here->code_point) && !joins_visible_characters(text, i, *here)) {
      escape_code_point(out, here->code_point);
      i += here->length - 1;
      continue;
    }
    out += text[i];
  }
  return out;
}

}  // namespace foldaway
