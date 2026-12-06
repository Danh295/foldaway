// The CLI's text kit: counting words, lowercasing and folding names as a Mac disk compares them.
#include <gtest/gtest.h>

#include <cstdint>
#include <cstddef>

#include "text.hpp"

namespace {
using foldaway::count;
using foldaway::fold_name;
using foldaway::lowercase;

TEST(Text, CountUsesTheSingularOnlyForOne) {
  EXPECT_EQ(count(std::size_t{1}, "file", "files"), "1 file");
  EXPECT_EQ(count(std::size_t{0}, "file", "files"), "0 files");
  EXPECT_EQ(count(std::int64_t{2}, "file needs", "files need"), "2 files need");
}

TEST(Text, LowercaseFoldsOnlyPlainLetters) {
  EXPECT_EQ(lowercase("Report.PDF"), "report.pdf");
  EXPECT_EQ(lowercase("\xC3\x84" "B"), "\xC3\x84" "b");  // "ÄB": the multi-byte letter is left as it is
}

TEST(Text, FoldNameMatchesCaseAndAccentSpellings) {
  // "Café.PDF" with é as one letter, and "cafe" + a combining acute accent + ".pdf".
  EXPECT_EQ(fold_name("Caf\xC3\xA9.PDF"), fold_name("cafe\xCC\x81.pdf"));
  EXPECT_NE(fold_name("cafe.pdf"), fold_name("caf\xC3\xA9.pdf"));
}

}  // namespace
