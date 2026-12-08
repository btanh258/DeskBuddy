#pragma once

#include <cstring>
#include <string_view>

namespace music_text {
// Columns are untoned, grave, acute, hook, tilde and dot below. Each row
// identifies the underlying vowel and its optional breve, circumflex or horn.
struct Vowel {
  char base;
  const char* shape;
  const char* letters[6];
};

inline std::string_view compose(std::string_view vowel, std::string_view mark) {
  static constexpr Vowel rows[] = {
    {'a', "", {"a","à","á","ả","ã","ạ"}}, {'A', "", {"A","À","Á","Ả","Ã","Ạ"}},
    {'a', "\u0306", {"ă","ằ","ắ","ẳ","ẵ","ặ"}}, {'A', "\u0306", {"Ă","Ằ","Ắ","Ẳ","Ẵ","Ặ"}},
    {'a', "\u0302", {"â","ầ","ấ","ẩ","ẫ","ậ"}}, {'A', "\u0302", {"Â","Ầ","Ấ","Ẩ","Ẫ","Ậ"}},
    {'e', "", {"e","è","é","ẻ","ẽ","ẹ"}}, {'E', "", {"E","È","É","Ẻ","Ẽ","Ẹ"}},
    {'e', "\u0302", {"ê","ề","ế","ể","ễ","ệ"}}, {'E', "\u0302", {"Ê","Ề","Ế","Ể","Ễ","Ệ"}},
    {'i', "", {"i","ì","í","ỉ","ĩ","ị"}}, {'I', "", {"I","Ì","Í","Ỉ","Ĩ","Ị"}},
    {'o', "", {"o","ò","ó","ỏ","õ","ọ"}}, {'O', "", {"O","Ò","Ó","Ỏ","Õ","Ọ"}},
    {'o', "\u0302", {"ô","ồ","ố","ổ","ỗ","ộ"}}, {'O', "\u0302", {"Ô","Ồ","Ố","Ổ","Ỗ","Ộ"}},
    {'o', "\u031B", {"ơ","ờ","ớ","ở","ỡ","ợ"}}, {'O', "\u031B", {"Ơ","Ờ","Ớ","Ở","Ỡ","Ợ"}},
    {'u', "", {"u","ù","ú","ủ","ũ","ụ"}}, {'U', "", {"U","Ù","Ú","Ủ","Ũ","Ụ"}},
    {'u', "\u031B", {"ư","ừ","ứ","ử","ữ","ự"}}, {'U', "\u031B", {"Ư","Ừ","Ứ","Ử","Ữ","Ự"}},
    {'y', "", {"y","ỳ","ý","ỷ","ỹ","ỵ"}}, {'Y', "", {"Y","Ỳ","Ý","Ỷ","Ỹ","Ỵ"}},
  };
  static constexpr const char* tones[] = {"", "\u0300", "\u0301", "\u0309", "\u0303", "\u0323"};
  for (const auto& row : rows) {
    for (unsigned tone = 0; tone < 6; ++tone) {
      if (vowel != row.letters[tone]) continue;
      if (!tone) {
        for (unsigned i = 1; i < 6; ++i)
          if (mark == tones[i]) return row.letters[i];
      }
      if (!*row.shape) {
        for (const auto& shaped : rows)
          if (row.base == shaped.base && mark == shaped.shape) return shaped.letters[tone];
      }
      return {};
    }
  }
  return {};
}

// Cast metadata can mix precomposed vowels with separate combining marks.
// Compose before applying the byte limit, preserving other UTF-8 verbatim.
template<size_t N>
void copy(char (&out)[N], std::string_view input) {
  size_t used = 0;
  while (!input.empty() && used < N - 1) {
    size_t bytes = 1;
    while (bytes < input.size() && (static_cast<unsigned char>(input[bytes]) & 0xc0) == 0x80) ++bytes;
    auto glyph = input.substr(0, bytes);
    input.remove_prefix(bytes);
    while (input.size() >= 2 && static_cast<unsigned char>(input.front()) == 0xcc) {
      const auto joined = compose(glyph, input.substr(0, 2));
      if (joined.empty()) break;
      glyph = joined;
      input.remove_prefix(2);
    }
    if (glyph.size() > N - 1 - used) break;
    std::memcpy(out + used, glyph.data(), glyph.size());
    used += glyph.size();
  }
  out[used] = '\0';
}
}  // namespace music_text
