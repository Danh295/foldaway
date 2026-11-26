// The real Filesystem adapter's dates, on a real file in a temporary folder.
#include <gtest/gtest.h>

#include <chrono>
#include <fstream>

#include "filesystem.hpp"
#include "harness.hpp"

namespace {
namespace fs = std::filesystem;
using std::chrono::hours;
using std::chrono::system_clock;

}  // namespace

TEST(FileDates, ReadsTheAddedAndModifiedDatesTheDiskRecords) {
  harness::Sandbox sandbox;
  const fs::path file = sandbox.downloads() / "report.pdf";
  std::ofstream(file) << "x";
  const auto now = system_clock::now();
  harness::set_file_dates(file, now - hours(24 * 365), now - hours(3));

  const auto dates = foldaway::RealFilesystem().file_dates(file);

  ASSERT_TRUE(dates.has_value());
  ASSERT_TRUE(dates->added.has_value());
  EXPECT_LT(std::chrono::abs(*dates->added - (now - hours(3))), std::chrono::seconds(1));
  EXPECT_LT(std::chrono::abs(dates->modified - (now - hours(24 * 365))), std::chrono::seconds(1));
}

TEST(FileDates, AFileThatIsNotThereHasNoDates) {
  harness::Sandbox sandbox;

  EXPECT_FALSE(foldaway::RealFilesystem().file_dates(sandbox.downloads() / "gone.pdf").has_value());
}

TEST(FileDates, WithoutARecordedAddedDateTheStatusChangeTimeStandsIn) {
  // A disk that records no date-added (exFAT, a network share): a copy that kept an old modified date still got a
  // new status-change time when it arrived, so that counts as its added date.
  const auto changed = system_clock::time_point(hours(24 * 20000));

  EXPECT_EQ(foldaway::added_date(std::nullopt, changed), changed);
  EXPECT_EQ(foldaway::added_date(changed - hours(5), changed), changed - hours(5));
}
