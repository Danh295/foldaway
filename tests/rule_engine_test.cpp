// Unit tests for the RuleEngine (src/rule_engine.hpp). Every case is plain values in, answer out: no files are
// touched and the clock is never read. The decisions the tests pin down are listed in rule_engine.hpp.
#include <gtest/gtest.h>

#include <chrono>
#include <cstdint>
#include <limits>
#include <string>
#include <vector>

#include "rule_engine.hpp"

namespace foldaway {
namespace {

using std::chrono::hours;
using std::chrono::system_clock;

const system_clock::time_point kNow = system_clock::time_point{} + hours(24 * 365 * 50);

Rule make_rule(std::string name) {
  Rule rule;
  rule.name = std::move(name);
  rule.destination = "/dest/" + rule.name;
  return rule;
}

FileDetails make_file(std::string name, std::uint64_t size = 0, hours age = hours(0)) {
  FileDetails file;
  file.name = std::move(name);
  file.size_bytes = size;
  file.modified = kNow - age;
  return file;
}

// The name of the winning Rule, or "<none>", so a failure message says which Rule won.
std::string winner(const FileDetails& file, const std::vector<Rule>& rules) {
  const Rule* rule = first_matching_rule(file, rules, kNow);
  return rule ? rule->name : "<none>";
}

TEST(RuleEngine, FirstMatchingRuleInFileOrderWins) {
  Rule first = make_rule("first");
  first.extensions = {"pdf"};
  Rule second = make_rule("second");
  second.extensions = {"pdf"};
  EXPECT_EQ(winner(make_file("a.pdf"), {first, second}), "first");
  EXPECT_EQ(winner(make_file("a.pdf"), {second, first}), "second");
}

TEST(RuleEngine, NoRulesMeansNoMatch) {
  EXPECT_EQ(winner(make_file("a.pdf"), {}), "<none>");
}

TEST(RuleEngine, RuleWithNoConditionsMatchesEveryFile) {
  const std::vector<Rule> rules = {make_rule("everything")};
  EXPECT_EQ(winner(make_file("a.pdf"), rules), "everything");
  EXPECT_EQ(winner(make_file("README"), rules), "everything");
  EXPECT_EQ(winner(make_file(".bashrc"), rules), "everything");
}

TEST(RuleEngine, ExtensionMatchesAnyOneOfTheListed) {
  Rule rule = make_rule("images");
  rule.extensions = {"png", "jpg"};
  EXPECT_EQ(winner(make_file("a.png"), {rule}), "images");
  EXPECT_EQ(winner(make_file("a.jpg"), {rule}), "images");
  EXPECT_EQ(winner(make_file("a.gif"), {rule}), "<none>");
}

TEST(RuleEngine, ExtensionIgnoresCase) {
  Rule rule = make_rule("pdfs");
  rule.extensions = {"pdf"};
  EXPECT_EQ(winner(make_file("REPORT.PDF"), {rule}), "pdfs");
  EXPECT_EQ(winner(make_file("Report.Pdf"), {rule}), "pdfs");
}

TEST(RuleEngine, ExtensionIsTheTextAfterTheLastDot) {
  Rule gz = make_rule("gz");
  gz.extensions = {"gz"};
  Rule tar_gz = make_rule("tar.gz");
  tar_gz.extensions = {"tar.gz"};
  EXPECT_EQ(winner(make_file("archive.tar.gz"), {gz}), "gz");
  Rule pdf = make_rule("pdf");
  pdf.extensions = {"pdf"};
  EXPECT_EQ(winner(make_file("report.final.v2.pdf"), {pdf}), "pdf");
  // A two-part extension is never matched: only the last part counts.
  EXPECT_EQ(winner(make_file("archive.tar.gz"), {tar_gz}), "<none>");
}

TEST(RuleEngine, FilesWithoutAnExtensionNeverMatchAnExtensionCondition) {
  Rule rule = make_rule("pdfs");
  rule.extensions = {"pdf"};
  Rule dotfile = make_rule("bashrc");
  dotfile.extensions = {"bashrc"};
  EXPECT_EQ(winner(make_file("README"), {rule}), "<none>");
  EXPECT_EQ(winner(make_file("notes."), {rule}), "<none>");
  // A leading dot starts a hidden file's name; it is not an extension.
  EXPECT_EQ(winner(make_file(".bashrc"), {dotfile}), "<none>");
  EXPECT_EQ(winner(make_file(".config.pdf"), {rule}), "pdfs");
}

TEST(RuleEngine, NameGlobMatchesTheWholeName) {
  Rule rule = make_rule("screenshots");
  rule.name_glob = "Screenshot *.png";
  EXPECT_EQ(winner(make_file("Screenshot 2026-11-18 at 10.00.png"), {rule}), "screenshots");
  EXPECT_EQ(winner(make_file("My Screenshot 1.png"), {rule}), "<none>");
  EXPECT_EQ(winner(make_file("Screenshot 1.png.bak"), {rule}), "<none>");
}

TEST(RuleEngine, NameGlobIgnoresCaseAndSupportsQuestionMarkAndBrackets) {
  Rule upper = make_rule("upper");
  upper.name_glob = "INVOICE-*";
  Rule single = make_rule("single");
  single.name_glob = "scan-?.pdf";
  Rule bracket = make_rule("bracket");
  bracket.name_glob = "photo-[0-9].jpg";
  EXPECT_EQ(winner(make_file("invoice-oct.pdf"), {upper}), "upper");
  EXPECT_EQ(winner(make_file("scan-1.pdf"), {single}), "single");
  EXPECT_EQ(winner(make_file("scan-12.pdf"), {single}), "<none>");
  EXPECT_EQ(winner(make_file("photo-7.jpg"), {bracket}), "bracket");
  EXPECT_EQ(winner(make_file("photo-x.jpg"), {bracket}), "<none>");
}

TEST(RuleEngine, NameGlobStarAlsoMatchesHiddenFiles) {
  Rule rule = make_rule("all-pdfs");
  rule.name_glob = "*.pdf";
  EXPECT_EQ(winner(make_file(".hidden.pdf"), {rule}), "all-pdfs");
}

TEST(RuleEngine, SizeBoundsAreInclusive) {
  Rule rule = make_rule("medium");
  rule.min_size_bytes = 100;
  rule.max_size_bytes = 200;
  EXPECT_EQ(winner(make_file("f", 99), {rule}), "<none>");
  EXPECT_EQ(winner(make_file("f", 100), {rule}), "medium");
  EXPECT_EQ(winner(make_file("f", 200), {rule}), "medium");
  EXPECT_EQ(winner(make_file("f", 201), {rule}), "<none>");
}

TEST(RuleEngine, EitherSizeBoundCanStandAlone) {
  Rule big = make_rule("big");
  big.min_size_bytes = 1000;
  Rule small = make_rule("small");
  small.max_size_bytes = 10;
  EXPECT_EQ(winner(make_file("f", 1000000), {big}), "big");
  EXPECT_EQ(winner(make_file("f", 999), {big}), "<none>");
  EXPECT_EQ(winner(make_file("f", 0), {small}), "small");
  EXPECT_EQ(winner(make_file("f", 11), {small}), "<none>");
}

TEST(RuleEngine, MinAgeIsMeasuredFromTheModifiedDateAndIsInclusive) {
  Rule rule = make_rule("old");
  rule.min_age_days = 2;
  EXPECT_EQ(winner(make_file("f", 0, hours(47)), {rule}), "<none>");
  EXPECT_EQ(winner(make_file("f", 0, hours(48)), {rule}), "old");  // a day is exactly 24 hours
  EXPECT_EQ(winner(make_file("f", 0, hours(49)), {rule}), "old");
}

TEST(RuleEngine, MinAgeOfZeroMatchesFilesModifiedUpToNow) {
  Rule rule = make_rule("any-age");
  rule.min_age_days = 0;
  EXPECT_EQ(winner(make_file("f", 0, hours(0)), {rule}), "any-age");
  EXPECT_EQ(winner(make_file("f", 0, hours(5)), {rule}), "any-age");
}

TEST(RuleEngine, AFileModifiedInTheFutureIsNotOldEnough) {
  Rule rule = make_rule("old");
  rule.min_age_days = 1;
  EXPECT_EQ(winner(make_file("f", 0, hours(-5)), {rule}), "<none>");
}

TEST(RuleEngine, AnAbsurdlyLargeMinAgeNeverMatchesAndDoesNotOverflow) {
  Rule rule = make_rule("never");
  rule.min_age_days = std::numeric_limits<std::int64_t>::max();
  EXPECT_EQ(winner(make_file("f", 0, hours(24 * 365 * 40)), {rule}), "<none>");
}

TEST(RuleEngine, EveryConditionOfARuleMustHold) {
  Rule rule = make_rule("old-big-pdf");
  rule.extensions = {"pdf"};
  rule.name_glob = "report-*";
  rule.min_size_bytes = 100;
  rule.min_age_days = 1;
  EXPECT_EQ(winner(make_file("report-1.pdf", 100, hours(24)), {rule}), "old-big-pdf");
  EXPECT_EQ(winner(make_file("report-1.txt", 100, hours(24)), {rule}), "<none>");  // wrong extension
  EXPECT_EQ(winner(make_file("notes-1.pdf", 100, hours(24)), {rule}), "<none>");   // wrong name
  EXPECT_EQ(winner(make_file("report-1.pdf", 99, hours(24)), {rule}), "<none>");   // too small
  EXPECT_EQ(winner(make_file("report-1.pdf", 100, hours(23)), {rule}), "<none>");  // too new
}

TEST(RuleEngine, ARuleThatFailsAConditionFallsThroughToTheNextRule) {
  Rule big_pdf = make_rule("big-pdf");
  big_pdf.extensions = {"pdf"};
  big_pdf.min_size_bytes = 1000;
  Rule any_pdf = make_rule("any-pdf");
  any_pdf.extensions = {"pdf"};
  const std::vector<Rule> rules = {big_pdf, any_pdf};
  EXPECT_EQ(winner(make_file("a.pdf", 5000), rules), "big-pdf");
  EXPECT_EQ(winner(make_file("a.pdf", 5), rules), "any-pdf");
}

TEST(RuleEngine, TheReturnedRuleIsTheOneInTheCallersList) {
  Rule rule = make_rule("only");
  const std::vector<Rule> rules = {rule};
  EXPECT_EQ(first_matching_rule(make_file("a"), rules, kNow), &rules[0]);
}

}  // namespace
}  // namespace foldaway
