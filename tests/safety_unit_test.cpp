// Small pieces of ticket 09 that the real program cannot be made to show in a test: control characters in names
// (the escaping itself) and the try-this message for a folder macOS has not given foldaway access to.
#include <gtest/gtest.h>

#include <system_error>

#include "printable.hpp"
#include "run_safety.hpp"

using foldaway::printable;

TEST(Printable, PlainNamesAreUnchanged) {
  EXPECT_EQ(printable("report (2).pdf"), "report (2).pdf");
  EXPECT_EQ(printable("caf\xC3\xA9.txt"), "caf\xC3\xA9.txt");  // accents are not control characters
  EXPECT_EQ(printable(""), "");
}

TEST(Printable, ControlCharactersAreEscaped) {
  EXPECT_EQ(printable("Icon\r"), "Icon\\r");
  EXPECT_EQ(printable("two\nlines"), "two\\nlines");
  EXPECT_EQ(printable("tab\there"), "tab\\there");
  EXPECT_EQ(printable("bell\x07"), "bell\\x07");
  EXPECT_EQ(printable("escape\x1B[31m"), "escape\\x1b[31m");
  EXPECT_EQ(printable("delete\x7F"), "delete\\x7f");
}

TEST(Printable, ABackslashIsDoubledSoItCannotPassForAnEscape) {
  EXPECT_EQ(printable("a\\nb"), "a\\\\nb");
  EXPECT_NE(printable("a\\nb"), printable("a\nb"));
  EXPECT_EQ(printable("\\x07"), "\\\\x07");
}

TEST(Printable, ControlsWrittenAsSeveralBytesAreEscaped) {
  EXPECT_EQ(printable("invoice\xE2\x80\xAE" "fdp.exe"), "invoice\\u{202e}fdp.exe");  // right-to-left override
  EXPECT_EQ(printable("a\xE2\x81\xA6" "b"), "a\\u{2066}b");                         // left-to-right isolate
  EXPECT_EQ(printable("csi\xC2\x9B" "2J"), "csi\\u{9b}2J");                         // C1 control
  EXPECT_EQ(printable("dash\xE2\x80\x94"), "dash\xE2\x80\x94");                     // an ordinary character nearby
  EXPECT_EQ(printable("cut\xE2\x80"), "cut\xE2\x80");                               // a broken sequence is kept
}

TEST(Printable, DirectionMarksAndLineSeparatorsAreEscaped) {
  EXPECT_EQ(printable("a\xE2\x80\x8F" "b"), "a\\u{200f}b");  // right-to-left mark
  EXPECT_EQ(printable("a\xE2\x80\x8E" "b"), "a\\u{200e}b");  // left-to-right mark
  EXPECT_EQ(printable("a\xD8\x9C" "b"), "a\\u{61c}b");        // Arabic letter mark
  EXPECT_EQ(printable("a\xE2\x80\xA8" "b"), "a\\u{2028}b");  // line separator
  EXPECT_EQ(printable("a\xE2\x80\xA9" "b"), "a\\u{2029}b");  // paragraph separator
}

// Ticket 12: invisible characters that hide text or make two names look the same.
TEST(Printable, EscapesInvisibleCharacters) {
  EXPECT_EQ(printable("a\xE2\x80\x8B" "b"), "a\\u{200b}b");  // zero width space
  EXPECT_EQ(printable("a\xE2\x80\x8C" "b"), "a\\u{200c}b");  // zero width non-joiner beside ASCII
  EXPECT_EQ(printable("a\xE2\x80\x8D" "b"), "a\\u{200d}b");  // zero width joiner beside ASCII
  EXPECT_EQ(printable("a\xE2\x81\xA0" "b"), "a\\u{2060}b");  // word joiner
  EXPECT_EQ(printable("a\xEF\xBB\xBF" "b"), "a\\u{feff}b");  // zero width no-break space (byte order mark)
  EXPECT_EQ(printable("a\xE2\x81\xAA" "b"), "a\\u{206a}b");  // first of the deprecated format characters
  EXPECT_EQ(printable("a\xE2\x81\xAF" "b"), "a\\u{206f}b");  // last of them
  EXPECT_EQ(printable("a\xE2\x80\x8A" "b"), "a\xE2\x80\x8A" "b");  // hair space, a visible space, is kept
}

// The joiners are part of emoji sequences and of Persian and Indic spelling: kept between two characters that are not
// ASCII, escaped beside an ASCII character or at either end, where they could only hide something.
TEST(Printable, KeepsJoinersInsideEmojiAndNonLatinScripts) {
  const std::string family = "\xF0\x9F\x91\xA8\xE2\x80\x8D\xF0\x9F\x91\xA9";  // man, ZWJ, woman
  EXPECT_EQ(printable(family + ".png"), family + ".png");
  const std::string persian = "\xD9\x85\xDB\x8C\xE2\x80\x8C\xD8\xAE\xD9\x88\xD8\xA7\xD9\x87\xD9\x85";  // ZWNJ inside
  EXPECT_EQ(printable(persian), persian);
  EXPECT_EQ(printable("\xE2\x80\x8D" "\xD9\x85"), "\\u{200d}\xD9\x85");  // at the start
  EXPECT_EQ(printable("\xD9\x85" "\xE2\x80\x8C"), "\xD9\x85\\u{200c}");  // at the end
  EXPECT_EQ(printable("\xD9\x85" "\xE2\x80\x8C" "x"), "\xD9\x85\\u{200c}x");  // next to ASCII on one side
  EXPECT_EQ(printable("\xD9\x85" "\xE2\x80\x8B" "\xD9\x85"), "\xD9\x85\\u{200b}\xD9\x85");  // the space: always
}

// A joiner is kept only between two visible characters: never in a run of joiners, beside another invisible or
// steering character, or beside a broken byte, where it could only hide something.
TEST(Printable, EscapesJoinersThatCouldHideSomething) {
  const std::string e = "\xC3\xA9";  // é
  EXPECT_EQ(printable(e + "\xE2\x80\x8D\xE2\x80\x8D" + e), e + "\\u{200d}\\u{200d}" + e);
  EXPECT_EQ(printable(e + "\xE2\x80\x8D\xE2\x80\xAE" + e), e + "\\u{200d}\\u{202e}" + e);
  EXPECT_EQ(printable(e + "\xE2\x80\x8B\xE2\x80\x8C" + e), e + "\\u{200b}\\u{200c}" + e);
  EXPECT_EQ(printable("\xA9\xE2\x80\x8D" + e), "\xA9\\u{200d}" + e);  // after a stray continuation byte
  EXPECT_EQ(printable(e + "\xE2\x80\x8D\xC3"), e + "\\u{200d}\xC3");  // before a cut-off character
}

TEST(Printable, EscapesTagCharacters) {
  EXPECT_EQ(printable("a\xF3\xA0\x80\x80" "b"), "a\\u{e0000}b");  // U+E0000
  EXPECT_EQ(printable("a\xF3\xA0\x81\x81" "b"), "a\\u{e0041}b");  // tag latin capital A
  EXPECT_EQ(printable("a\xF3\xA0\x81\xBF" "b"), "a\\u{e007f}b");  // cancel tag
  EXPECT_EQ(printable("\xF0\x9F\x98\x80"), "\xF0\x9F\x98\x80");   // an emoji (four bytes too) is kept
  EXPECT_EQ(printable("cut\xF3\xA0\x81"), "cut\xF3\xA0\x81");     // a broken sequence is kept
}

TEST(SourceProblemMessage, ADeniedFolderSaysWhatToTry) {
  const foldaway::SourceProblem problem{"/home/Downloads", std::error_code(EPERM, std::generic_category())};

  const std::string message = foldaway::source_problem_message(problem, "/home");

  EXPECT_NE(message.find("Source folder ~/Downloads cannot be read: Operation not permitted"), std::string::npos)
      << message;
  EXPECT_NE(message.find("foldaway run"), std::string::npos) << message;
  EXPECT_NE(message.find("System Settings"), std::string::npos) << message;
}

TEST(SourceProblemMessage, OtherProblemsGiveTheSystemsWordsOnly) {
  const foldaway::SourceProblem problem{"/home/Gone", std::error_code(ENOENT, std::generic_category())};

  EXPECT_EQ(foldaway::source_problem_message(problem, "/home"),
            "Source folder ~/Gone cannot be read: No such file or directory");
}

TEST(SourceProblemMessage, ControlCharactersInTheFolderNameAreEscaped) {
  const foldaway::SourceProblem problem{"/home/a\nb", std::error_code(ENOENT, std::generic_category())};

  EXPECT_EQ(foldaway::source_problem_message(problem, "/home"),
            "Source folder ~/a\\nb cannot be read: No such file or directory");
}
