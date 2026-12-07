#pragma once
#include <chrono>
#include <filesystem>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

#include "clock.hpp"
#include "config.hpp"
#include "filesystem.hpp"
#include "journal.hpp"

namespace foldaway {

class LockedSession;
class Rules;
struct Hooks;
struct RunPlan;
struct PreviewPlan;

// Why a file is left alone. Words come from GLOSSARY.md ("Skip reason").
enum class SkipReason {
  no_matching_rule,
  wrong_kind_of_item,
  different_disk,
  // The matching Rule's destination is the file's own Source folder, so there is nowhere to move it. Without this,
  // the file would collide with itself and be renamed "name (2)" on every Run.
  already_in_destination,
  // The matching Rule's destination, or a folder above it, is a regular file, so the move could never happen.
  destination_not_a_folder,
  // A name foldaway never plans, such as Finder's own ".DS_Store".
  excluded,
  // An unfinished download: a temporary download name, or a file whose size, modified time or identity changed
  // while it was being checked (see Planner::kSettleWait).
  still_downloading,
  // The file matches a Rule but is not idle yet; detail says how long is left. It waits for that Rule.
  not_idle_yet,
  // The file's dates could not be read (it vanished after listing, or no permission), so its idle time is unknown.
  unreadable_file,
  // The file's latest date is later than now, so its idle time cannot be told; detail names the date. Not moved while
  // it is, unless the Rule's idle time is 0, which moves a settled file whatever its dates say.
  date_in_future,
  // Given only by the re-check just before a move (Planner::recheck). The Source folder or the destination folder is
  // no longer the folder the Plan saw (it was replaced, or a folder appeared where the Plan saw none); detail says
  // which.
  folder_changed,
  // Every "name (N)" up to the Mover's limit was taken.
  name_collision_unresolved,
  // The move was refused for another reason; detail gives the system's words.
  move_failed,
  // The destination is a folder nothing may be moved into (see Planner::reserve_folder).
  destination_reserved,
  // foldaway may not look at the destination folder, or inside it (no permission, say), so it cannot tell its disk
  // or which names are taken; detail gives the system's words. Never taken to mean "free" or "taken".
  destination_unchecked,
  // The destination is, by another spelling or a link, one of the other Source folders, which `rules check` refuses
  // when it is spelled the same.
  destination_is_source,
  // The file is at a path of a Move whose outcome is unknown (needs review, not yet resolved): it may be that very
  // file, so nothing is done with it until a person looks (`review resolve`). detail says how to resolve it.
  needs_review,
  // The file was already idle at the Backlog cutoff: at setup the user chose to leave the idle files already there
  // alone for good (ticket 13). No detail; `status` says how to change that choice.
  backlog,
};

// How far a Plan goes for each file.
enum class PlanDepth {
  full,        // every check: destination, idle time, collision naming
  match_only,  // stop once the matching Rule is known: no dates, no destination. A file a Rule matches then has
               // rule_name set and neither skip nor destination. For `unsorted`, which only lists unmatched files.
               // The name checks (excluded, temporary download name) still apply; the readiness wait does not.
};

// Plain words for a Skip reason, as printed: "no matching rule".
const char* describe(SkipReason reason);

// A name with a collision counter: "report.pdf" with counter 2 is "report (2).pdf"; "README" is "README (2)". The
// counter goes before the last extension only ("archive.tar (2).gz"); a leading dot starts a hidden name and a
// trailing dot ends one, so neither is an extension (".env (2)", "notes. (2)").
std::string with_counter(const std::string& name, int counter);

// Whether path is folder itself or somewhere below it, ignoring letter case (and accent spelling) as a Mac disk
// does, and following symbolic links: by spelling, or because some existing folder at or above path is the folder
// (or the nearest existing folder above it) as the disk sees it, with the right names below. Reads the disk only
// through filesystem.
bool at_or_below(const Filesystem& filesystem, const std::filesystem::path& path,
                 const std::filesystem::path& folder);

// What the Planner saw of a file that moves, which it compares again just before the move (Planner::recheck) and
// gives the Mover for the intent record (Planner::intent). Private to the Planner: no other module reads or sets it.
class SeenAtPlan {
 private:
  friend class Planner;
  // The file's size, modified time and identity at the readiness check's second look.
  std::optional<FileState> settled_as;
  // The Rule that matched (also kept with the Move as a frozen copy), the Source folder's identity, and the nearest
  // folder at or above the destination folder that existed when the Plan was made (the destination folder itself if
  // it existed), with its identity.
  std::optional<Rule> rule;
  // The matched Rule's idle time in hours, from the RulesFile the Plan was made from, so the re-check and the intent
  // record need no second copy of the Rules.
  std::int64_t idle_hours = 0;
  std::optional<FolderIdentity> source_folder_seen;
  std::filesystem::path destination_anchor;
  std::optional<FolderIdentity> destination_anchor_seen;
};

// One decision of the Plan: a file that would move to a destination by a Rule, or an item left alone and why.
struct Decision {
  std::filesystem::path source_folder;  // the Source folder the item is in, as named in the rules file
  std::filesystem::path source;       // the item's full path inside its Source folder
  std::string rule_name;              // the Rule that matched (also for a skipped file); empty when none matched
  std::filesystem::path destination;  // the predicted full path, including any "name (2).pdf" counter; empty
                                      // when the item is left alone
  std::optional<SkipReason> skip;     // set when the item is left alone
  std::string detail;                 // more about the skip, e.g. "folder" for wrong_kind_of_item; may be empty
  // What the Planner saw of a file that moves, for its re-check just before the move; only the Planner reads it.
  SeenAtPlan seen;

  // A match-only Plan leaves both skip and destination empty, so a move needs a destination too.
  bool moves() const { return !skip.has_value() && !destination.empty(); }
};

// A Source folder that could not be read at all, so none of its files are in the Plan.
struct SourceProblem {
  std::filesystem::path folder;
  std::error_code error;
};

// Every Source folder of the rules file, so no file is moved into another one: by identity for those that exist,
// and by path (links followed, letter case ignored) for those that do not exist yet, which a move could create.
struct SourceFolders {
  std::set<FolderIdentity> identities;
  std::vector<std::filesystem::path> paths;
};

struct Plan {
  std::chrono::system_clock::time_point planned_at;
  std::vector<Decision> decisions;  // Source folders in rules-file order, items in each sorted by name
  std::vector<SourceProblem> problems;
  // The Source folders that were read, in rules-file order, including empty ones (a folder in problems is not here).
  std::vector<std::filesystem::path> folders_read;
  SourceFolders source_folders;
};

// The Planner: reads the Source folders through the Filesystem and asks the RuleEngine about each file. It only
// reads; nothing on disk changes. It takes the file system and the clock as inputs so tests can supply both.
//
// Commands ask it for a Plan by purpose (planner_purposes.cpp), which sets today's deliberate differences between
// them; the needs-review holds, the Backlog cutoff and the reserved data folder come from the Session, and the
// readiness wait's length from the Hooks. The setters below are for the Planner's own tests.
class Planner {
 public:
  // --- A Plan for a named purpose ---

  // For a Run: everything. The reserved data folder, the holds for Moves needing review, the enabled Learned rules
  // (added to rules, after the rules file's own) and the Backlog cutoff, read through session in that order, then the
  // Plan, with the readiness wait. Call after Recovery, so a Move it just flagged is held. Throws DatabaseError if the
  // Record cannot be read; nothing is planned then. The Planner comes back with the Plan: the Mover asks it to
  // re-check each Decision just before its rename (recheck).
  static RunPlan for_run(const LockedSession& session, Rules& rules, const Hooks& hooks);

  // For a preview (the dry run and `why`): the Plan a Run would make now, the same as for_run, read through an
  // unlocked Session that takes no Lock, runs no Recovery and makes nothing. With no Record yet there is nothing to
  // hold back. A Record that cannot be read does not stop it: the Plan is made without whatever could not be read
  // (holds, Learned rules, the Backlog cutoff), and the warning names who (as in "the dry run").
  static PreviewPlan preview(const std::filesystem::path& home, Rules& rules, const Filesystem& filesystem,
                             const Clock& clock, const Hooks& hooks, const std::string& who);

  // For `start`'s setup summary: as for a Run, but the Backlog is shown, not held back (the question is about it).
  // Throws DatabaseError if the Record cannot be read.
  static Plan setup_summary(const LockedSession& session, Rules& rules, const Hooks& hooks);

  // Match only (`unsorted`): which Rule matches each file, nothing more: no dates, no destinations, no holds, no
  // readiness wait (PlanDepth::match_only).
  static Plan match_only(const RulesFile& rules, const Filesystem& filesystem, const Clock& clock);

  // `fix`'s check of the folder a person chose for file: why it could not move there, if any, by the Plan's own
  // destination checks, with foldaway's data folder under home reserved and every Source folder of rules (by identity
  // where it exists, and by path, existing or not) kept from receiving it. Sets detail for a reason that has one.
  static std::optional<SkipReason> fix_folder_problem(const Filesystem& filesystem, const Clock& clock,
                                                      const std::filesystem::path& home, const RulesFile& rules,
                                                      const std::filesystem::path& file,
                                                      const std::filesystem::path& folder, std::string& detail);

  // --- The Planner itself ---

  // The highest "name (N)" counter tried before giving up on a name, in the Plan and in the Mover.
  static constexpr int kMaxCounter = 9999;

  // The readiness check, a heuristic: a plain file under an ordinary name is settled only if its size and modified
  // time are the same on two looks this far apart (one wait for the whole Plan, even when idle_hours is 0). It
  // catches a download written under its final name that is still growing or was paused mid-write within the gap;
  // it cannot catch one paused for longer, which the idle time covers.
  static constexpr std::chrono::seconds kSettleWait{3};

  Planner(const Filesystem& filesystem, const Clock& clock, std::chrono::seconds settle_wait = kSettleWait)
      : filesystem_(filesystem), clock_(clock), settle_wait_(settle_wait) {}

  // A folder nothing may be moved into or below (foldaway's own data folder, where SQLite deletes files named like
  // its journal and needs its journal's name free). See at_or_below for how it is compared.
  void reserve_folder(const std::filesystem::path& folder) { reserved_path_ = folder; }

  // A path of a Move that needs review (its original or its destination): any item there is left alone as "needs
  // review", with detail as the Skip's detail. Compared as a Mac disk compares names (letter case and accents folded,
  // "." parts dropped), so another spelling of the Source folder does not slip past it.
  void hold_for_review(const std::filesystem::path& path, std::string detail);

  // The Backlog cutoff: a file a Rule matches that was added before cutoff and already idle at it, by that Rule's
  // idle time (see in_backlog: opening or changing it later does not free it), is left alone as "in the Backlog",
  // before the idle check. A file not yet idle at the cutoff, or added at or after it, is tidied as usual.
  void leave_backlog_before(std::chrono::system_clock::time_point cutoff) { backlog_cutoff_ = cutoff; }

  Plan plan(const RulesFile& rules, PlanDepth depth = PlanDepth::full) const;

  // What the intent record holds for a Decision that moves: its paths, the Rule's name, the Rule frozen with its idle
  // time (as the Plan saw it), and the file as the readiness check saw it. Empty for a Decision that does not move.
  static std::optional<PlannedMove> intent(const Decision& decision);
  // The same, with the idle time taken from rules instead. Kept only for the existing planner_recheck_test
  // (ticket 37).
  static std::optional<PlannedMove> intent(const Decision& decision, const RulesFile& rules);

  // How much the re-check looks at: everything, or (between "name (N)" attempts) all but the dates.
  enum class RecheckDepth { full, quick };

  // The re-check of one Decision just before its rename, which the Mover asks for before every attempt: why the file
  // can no longer move as planned, if anything changed since the Plan was made. In order: the Source folder is the
  // one the Plan saw; the file is still there and settled as the readiness check saw it; (full only) it is still
  // idle, its dates read again and counted to the time of this check, not the Plan's; the destination passes the
  // Plan's own checks against source_folders (Plan::source_folders); the nearest existing folder at or above the
  // destination folder is the one the Plan saw, or one in made_this_run (folders the Run made); and, last, so
  // nothing slow comes between it and the rename, the file is still settled. The idle time is the one the Plan saw.
  // Sets detail for a reason that has one.
  std::optional<SkipReason> recheck(const Decision& decision, const SourceFolders& source_folders,
                                    const std::set<FolderIdentity>& made_this_run, RecheckDepth depth,
                                    std::string& detail) const;
  // The same, with the idle time taken from rules (the RulesFile the Plan was made from). Kept only for the existing
  // planner_recheck_test (ticket 37).
  std::optional<SkipReason> recheck(const Decision& decision, const RulesFile& rules,
                                    const SourceFolders& source_folders,
                                    const std::set<FolderIdentity>& made_this_run, RecheckDepth depth,
                                    std::string& detail) const;

  // Whether the file still has the size, modified time and identity (disk and inode) the Plan saw. False for a
  // Decision that does not move or a file that changed or vanished since. Part of the re-check; public only for the
  // Planner's existing tests (ticket 37).
  bool still_settled(const Decision& decision) const;

 private:
  // Why a file in a Source folder (named by its identity and disk) could not move into this destination folder, if
  // any: the Plan's own destination checks, asked again by the re-check and by fix_folder_problem. Sets detail for a
  // reason that has one.
  std::optional<SkipReason> destination_problem(const std::optional<FolderIdentity>& source_id,
                                                std::optional<std::uint64_t> source_disk,
                                                const std::filesystem::path& destination,
                                                const SourceFolders& source_folders,
                                                std::string& detail) const;

  // The nearest existing folder at or above path (path itself if it is a folder), with its identity. Empty
  // identity if not even "/" can be looked at.
  struct ExistingFolder {
    std::filesystem::path path;
    std::optional<FolderIdentity> identity;
  };
  ExistingFolder nearest_existing_folder(const std::filesystem::path& path) const;

  // A file that would move once it passes the readiness check, with what the first look saw. Its destination name
  // is chosen only after the check, so a file that is still changing does not take a name from one that moves.
  struct Candidate {
    std::size_t index = 0;                // into Plan::decisions
    std::filesystem::path folder;         // the Rule's destination folder
    std::optional<FolderIdentity> source_id;
    std::optional<std::uint64_t> source_disk;
    std::uint64_t listed_size = 0;        // the size the listing gave, which the Rule was matched against
    std::optional<FileState> first_look;
    const Rule* rule = nullptr;           // into the RulesFile being planned
    std::int64_t idle_hours = 0;          // the Rule's idle time from that RulesFile
  };
  // Waits once, looks at each candidate again, and either names its destination or leaves it alone with a reason.
  void settle_and_name(Plan& plan, const std::vector<Candidate>& candidates, std::set<std::string>& claimed) const;

  // destination_problem's answers within one look at the disk, so a destination is looked up once per look, not
  // once per file. Keyed by Source folder and destination.
  struct DestinationVerdict {
    std::optional<SkipReason> skip;
    std::string detail;
  };
  using DestinationCache = std::map<std::pair<std::string, std::string>, DestinationVerdict>;
  const DestinationVerdict& destination_verdict(DestinationCache& cache, const std::filesystem::path& source_folder,
                                                const std::optional<FolderIdentity>& source_id,
                                                std::optional<std::uint64_t> source_disk,
                                                const std::filesystem::path& destination,
                                                const SourceFolders& source_folders) const;

  // The first of "name", "name (2)", "name (3)"... up to kMaxCounter in the folder that is neither on disk nor
  // claimed by an earlier file of this Plan; claims it. Empty when none is free. folder_key is claim_folder_key(folder).
  std::optional<std::filesystem::path> free_name(const std::filesystem::path& folder, const std::string& folder_key,
                                  const std::string& name, std::set<std::string>& claimed) const;
  // The re-check and the intent record, with the idle time to use.
  static std::optional<PlannedMove> intent_with(const Decision& decision, std::int64_t idle_hours);
  std::optional<SkipReason> recheck_with(const Decision& decision, std::int64_t idle_hours,
                                         const SourceFolders& source_folders,
                                         const std::set<FolderIdentity>& made_this_run, RecheckDepth depth,
                                         std::string& detail) const;
  // True if the file in decision is idle for rule at now (the Plan's one time); otherwise sets decision's Skip reason and detail.
  bool check_idle(Decision& decision, const Rule& rule, const RulesFile& rules,
                  std::chrono::system_clock::time_point now) const;
  // What a destination folder's claimed names are remembered under, so two spellings of one folder share their
  // names: looked up once per folder per Plan. A name's key is fold_name(folder key + "/" + name).
  std::string claim_folder_key(const std::filesystem::path& folder) const;

  const Filesystem& filesystem_;
  const Clock& clock_;
  std::chrono::seconds settle_wait_;
  std::filesystem::path reserved_path_;
  std::map<std::string, std::string> held_;  // folded path -> detail, from hold_for_review
  std::optional<std::chrono::system_clock::time_point> backlog_cutoff_;
};

// A Plan for a Run, with the Planner that made it.
struct RunPlan {
  Planner planner;
  Plan plan;
};

// A Plan for a preview, with the warning to give when foldaway's Record exists but cannot be read: one line of plain
// text (never escaped: escape it as a whole where it is printed) naming who, such as "<the database's words>; the
// dry run cannot tell which files ...". Empty when the Record was read, or there is none yet.
struct PreviewPlan {
  Plan plan;
  std::optional<std::string> warning;
};

}  // namespace foldaway
