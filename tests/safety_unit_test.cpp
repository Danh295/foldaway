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
