#pragma once
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include "clock.hpp"
#include "filesystem.hpp"
#include "journal.hpp"
#include "mover.hpp"
#include "rule.hpp"
#include "rules.hpp"
#include "session.hpp"

namespace foldaway {

// `fix <file>` (ticket 14) as Tidying calls (tidying.hpp; spec-core-reshape.md, Questions). fix asks the user twice
// (where the file goes, and whether to learn from it), and the Lock is not held while they answer, so a timer Run is
// not turned away meanwhile. So it is three calls the CLI asks between:
//   1. fix_look: in its own locked Session (Recovery first) finds where the file is, and lets the Lock go;
//   2. fix_folder: checks the folder the user typed and says whether "from now on" may be offered, or that the
//      look's Learned-rules read failed (no Session);
//   3. fix: in a second locked Session (Recovery again) checks the file and its place did not change, moves it and
//      adds the Learned rule.
// Like a Run, every way each call ends is a report kind carrying what was gathered (Recovery's outcome), never a
// thrown error. Each takes the Rules the CLI read for fix (RulesPurpose::fix, foldaway's own data folder left out) and
// the command Filesystem (command_filesystem in hooks.hpp), which must outlive the call.

// What fix_look found.
struct FixLook {
  enum class Ended {
    moved_by_foldaway,  // still where a done Move of a sort or fix Run put it (move): the questions may be asked
    in_source,          // directly inside a Source folder: the questions may be asked
    no_file,            // nothing at path (as typed, made absolute); no Session was opened
    not_a_file,         // something at path that is not a plain file (a folder, a link) or cannot be looked at; a bare
                        // name is then not looked for elsewhere; no Session was opened
    no_match,           // a bare name not in the working folder, and no file by that name in a Source folder or
                        // where foldaway moved one (path: as typed, made absolute)
    several_matches,    // a bare name not in the working folder, and more than one file by it (matches): fix never
                        // guesses, so nothing is moved
    source_unread,      // a bare name not in the working folder, at most one file by it (matches), and a Source folder
                        // that could not be read and may hold another (source_problems): not guessed either
    session_failed,     // session_error: taking the Lock, opening the Record or saving Recovery failed
    record_unreadable,  // the Record could not be read (database_error); nothing was moved
    held_for_review,    // a Move needing review holds this file (held_by): fix leaves it alone
    elsewhere,          // foldaway did not move it and it is not in a Source folder: fix leaves it alone
  };
  Ended ended = Ended::elsewhere;
  // The file, under the name the disk keeps for it (a Mac disk may open it under another letter case).
  std::filesystem::path path;
  RecoveryOutcome recovery;  // what the first look's Recovery settled
  std::optional<SessionError> session_error;
  std::string database_error;  // raw
  std::int64_t held_by = 0;    // held_for_review: the Move to resolve
  std::optional<MoveOfFile> move;  // moved_by_foldaway: the Move that left it here
  // several_matches, source_unread: each file, in the order people read names.
  std::vector<std::filesystem::path> matches;
  std::vector<SourceProblem> source_problems;  // several_matches, source_unread: Source folders that were not read

  // For the questions (moved_by_foldaway, in_source only):
  FileState identity;          // the file as it was looked at; the do call refuses if it is not exactly this
  std::string extension;       // lowercase, no dot; empty for a file with no extension
  // The enabled Learned rules for extension when looked at. Read here, under the Lock, so fix_folder needs no
  // Session.
  std::vector<LearnedRule> learned_for_extension;
  // Raw: why they could not be read. The questions may still be asked: as before the reshape, fix_folder tells it
  // only once the folder typed has been checked.
  std::optional<std::string> learned_error;

  bool may_ask() const { return ended == Ended::moved_by_foldaway || ended == Ended::in_source; }
};

// What fix_folder made of the folder the user typed.
struct FixFolder {
  enum class Ended {
    usable,           // folder may be used: see offer
    not_usable,       // not a full path starting with / or ~/, or it has ".."
    cannot_go_there,  // the Planner's check refused folder: problem (and detail) say why
    record_unreadable,  // folder may be used, but the look could not read the Learned rules (database_error)
  };
  // Whether to ask "From now on, move .ext files to folder?". Only for an extension no hand-written Rule covers (a
  // Learned rule for it could never fire), never for a file with no extension.
  enum class Offer {
    none,                // no extension
    rules_file_covers,   // covering_rule in the rules file sends every such file somewhere
    learned_rule_sends,  // learned already sends such files to folder
    ask,
  };
  Ended ended = Ended::not_usable;
  std::filesystem::path folder;     // usable, cannot_go_there: the folder, absolute and plain
  std::optional<SkipReason> problem;  // cannot_go_there
  std::string detail;                 // cannot_go_there: more about problem; may be empty
  Offer offer = Offer::none;
  std::string covering_rule;           // rules_file_covers: the Rule's name
  std::optional<LearnedRule> learned;  // learned_rule_sends
  std::string database_error;          // record_unreadable: raw
};

// What the do call did.
struct FixReport {
  enum class Ended {
    tried,                   // the Mover tried the move: see outcome, then learning
    session_failed,          // session_error
    held_for_review,         // Recovery just flagged this file (a Run stopped while the user answered): held_by
    changed_while_answered,  // the file or its place is not what the look found: nothing was moved
    cannot_go_there,         // the folder check, made again, refused: problem and detail
    record_unreadable,       // reading the Record or saving the intent record failed (database_error) first
  };
  // What became of the Learned rule the user said yes to (tried and moved only).
  enum class Learning {
    not_asked,     // the user said no, was not asked, or the file did not move
    already_sent,  // learned_rule (enabled) already sends these files to the folder: none was added
    added,         // learned_rule was added; switched_off lists the ones for its extension it turned off
    not_saved,     // learning_error: the file did move
  };
  Ended ended = Ended::tried;
  std::filesystem::path path;  // the file (the look's path)
  RecoveryOutcome recovery;    // what the second look's Recovery settled
  std::optional<SessionError> session_error;
  std::int64_t held_by = 0;
  std::optional<SkipReason> problem;
  std::string detail;
  std::string database_error;  // raw
  FixOutcome outcome;          // tried
  Learning learning = Learning::not_asked;
  std::optional<LearnedRule> learned_rule;
  std::vector<LearnedRule> switched_off;
  std::string learning_error;  // raw
};

namespace tidying {

// The first look. file is as the user typed it (made absolute against the working folder). A bare name (no "/") with
// no file by it in the working folder is looked up as `why` looks it up (FileLookup): among the files in the Source
// folders and the files foldaway moved that are still where it left them, under whatever name; exactly one, with every
// Source folder read, is the file. Opens a locked Session only if a Record exists (with none it makes nothing and only
// the Source folders place the file), refusing if the Lock is held; the Lock is let go before it returns.
FixLook fix_look(const std::filesystem::path& home, const Rules& rules, const std::string& file,
                 Filesystem& filesystem, const Clock& clock);

// The folder the user typed for look (which may_ask): whether it may be used, and the offer, or that the look's
// Learned-rules read failed. Opens no Session.
FixFolder fix_folder(const std::filesystem::path& home, const Rules& rules, const FixLook& look,
                     const std::string& typed, const Filesystem& filesystem, const Clock& clock);

// The do call: moves look's file into folder (usable by fix_folder) as a Run of kind fix, and adds a Learned rule for
// its extension if learn (the user said yes). Opens a locked Session (making the Record if there is none), refusing if
// the Lock is held, and checks again under it: the file is held for review, unchanged, foldaway's Move of it, the
// folder, and the Learned rule. The Lock is let go before it returns.
FixReport fix(const std::filesystem::path& home, const Rules& rules, const FixLook& look,
              const std::filesystem::path& folder, bool learn, Filesystem& filesystem, const Clock& clock);

}  // namespace tidying
}  // namespace foldaway
