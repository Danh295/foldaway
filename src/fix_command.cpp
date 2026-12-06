#include "fix_command.hpp"

#include <unistd.h>

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <istream>
#include <memory>
#include <optional>
#include <ostream>
#include <string_view>
#include <system_error>
#include <utility>
#include <variant>

#include "clock.hpp"
#include "session.hpp"
#include "session_report.hpp"
#include "database.hpp"
#include "record.hpp"
#include "filesystem.hpp"
#include "learned_rules.hpp"
#include "mover.hpp"
#include "paths.hpp"
#include "planner.hpp"
#include "printable.hpp"
#include "prompt.hpp"
#include "review_command.hpp"
#include "rule_engine.hpp"
#include "text.hpp"

namespace foldaway {

namespace {

// Where the file is, as fix sees it.
struct Found {
  enum class Where {
    moved_by_foldaway,  // still where a done Move of a sort or fix Run put it
    in_source,          // directly inside a Source folder
    elsewhere,          // anything else: someone else moved it there, so fix leaves it alone
  };
  Where where = Where::elsewhere;
  std::optional<MoveOfFile> move;  // for moved_by_foldaway
};

// The same file: the same disk and inode. Size and modified time are not compared, so a file the user edited after
// foldaway moved it still counts as the one foldaway moved.
bool same_file(const std::optional<FileState>& a, const FileState& b) {
  return a && a->disk == b.disk && a->inode == b.inode;
}

// The file's name as the disk keeps it. A Mac disk that ignores letter case (and how an accent is written) opens
// "Report.pdf" for "REPORT.PDF", so the name typed may differ from the file's own; fix uses the disk's name for the
// file's new name, its record and every message. The name typed if no entry in the folder is this file by another
// spelling.
std::string name_on_disk(const Filesystem& filesystem, const std::filesystem::path& path, const FileState& state) {
  const std::string typed = path.filename().string();
  const FolderListing listing = filesystem.list_folder(path.parent_path());
  for (const FolderEntry& entry : listing.entries) {
    if (entry.name == typed) return typed;
  }
  const std::string key = fold_name(typed);
  for (const FolderEntry& entry : listing.entries) {
    if (fold_name(entry.name) == key && same_file(filesystem.file_state(path.parent_path() / entry.name), state)) {
      return entry.name;
    }
  }
  return typed;
}

Found classify(const Filesystem& filesystem, Database* database, const RulesFile& rules,
               const std::filesystem::path& path, const FileState& state) {
  if (database) {
    // The newest done Move of this file that put it where it is now (by whatever spelling the user typed).
    // The path typed must be that destination too, in the same folder under the same name (letter case aside), so a
    // hard link elsewhere or under another name is not taken for the file foldaway moved.
    const std::optional<FolderIdentity> here = filesystem.folder_identity(path.parent_path());
    for (const MoveOfFile& m : database->done_moves_of_file(state.disk, state.inode)) {
      if (!same_file(filesystem.file_state(m.destination), state)) continue;
      if (!here || filesystem.folder_identity(m.destination.parent_path()) != here) continue;
      if (lowercase(m.destination.filename().string()) != lowercase(path.filename().string())) continue;
      return {Found::Where::moved_by_foldaway, m};
    }
  }
  const std::optional<FolderIdentity> folder = filesystem.folder_identity(path.parent_path());
  if (folder) {
    for (const std::filesystem::path& source : rules.sources) {
      if (filesystem.folder_identity(source) == folder) return {Found::Where::in_source, std::nullopt};
    }
  }
  return {};
}

// The folder the user typed, if it is one foldaway can use: absolute or starting with "~/", with no "..".
std::optional<std::filesystem::path> folder_from(const std::string& text, const std::filesystem::path& home) {
  const std::filesystem::path path(expand_home(text, home));
  if (!path.is_absolute()) return std::nullopt;
  for (const std::filesystem::path& part : path) {
    if (part == "..") return std::nullopt;
  }
  std::filesystem::path folder = path.lexically_normal();
  if (folder.filename().empty() && folder != folder.root_path()) folder = folder.parent_path();
  return folder;
}

// Every Source folder, by identity where it exists and by path, as the Plan gathers them.
SourceFolders source_folders_of(const Filesystem& filesystem, const RulesFile& rules) {
  SourceFolders folders;
  for (const std::filesystem::path& source : rules.sources) {
    if (const auto id = filesystem.folder_identity(source)) folders.identities.insert(*id);
    folders.paths.push_back(source);
  }
  return folders;
}

// Why the file may not go into folder, in words, or nothing if it may.
std::optional<std::string> folder_problem(const Filesystem& filesystem, const Planner& planner,
                                          const RulesFile& rules, const std::filesystem::path& path,
                                          const std::filesystem::path& folder) {
  std::string detail;
  const std::filesystem::path from = path.parent_path();
  const std::optional<SkipReason> problem = planner.destination_problem(
      filesystem.folder_identity(from), filesystem.disk_of(from), folder, source_folders_of(filesystem, rules), detail);
  if (!problem) return std::nullopt;
  std::string text = *problem == SkipReason::already_in_destination ? "it is already in that folder"
                                                                     : describe(*problem);
  if (!detail.empty()) text += " (" + detail + ")";
  return text;
}

// The first hand-written Rule that sends every file with this extension somewhere: one whose only condition is a
// list holding the extension, or one with no conditions at all. A Learned rule for it could then never fire. A Rule
// that also needs a name or a size covers only some such files, so it does not count.
const Rule* rule_covering(const RulesFile& rules, const std::string& extension) {
  for (const Rule& rule : rules.rules) {
    if (rule.learned_id || rule.name_glob || rule.min_size_bytes || rule.max_size_bytes) continue;
    const bool lists = std::find(rule.extensions.begin(), rule.extensions.end(), extension) != rule.extensions.end();
    if (lists || rule.extensions.empty()) return &rule;
  }
  return nullptr;
}

// The enabled Learned rule that already sends this extension to this folder, if any. Throws DatabaseError.
std::optional<LearnedRule> enabled_rule_sending(Database& database, const std::string& extension,
                                                const std::filesystem::path& folder) {
  for (const LearnedRule& rule : Record(database).enabled_learned_rules()) {
    if (rule.extension == extension && rule.destination == folder) return rule;
  }
  return std::nullopt;
}

// The needs-review Move (not yet resolved) holding this very file, if any: recovery could not tell what became of
// it, so nothing is done with the file until a person looks (ticket 11).
std::optional<std::int64_t> held_for_review(const Filesystem& filesystem, Database* database, const FileState& state) {
  if (!database) return std::nullopt;
  for (const ReviewHold& hold : Record(*database).holds()) {
    if (same_file(filesystem.file_state(hold.path), state)) return hold.move_id;
  }
  return std::nullopt;
}

bool refuse_if_held(const Filesystem& filesystem, Database* database, const FileState& state,
                    const std::filesystem::path& path, const std::filesystem::path& home, std::ostream& err) {
  const std::optional<std::int64_t> move = held_for_review(filesystem, database, state);
  if (!move) return false;
  err << display_path(path, home) << " is held by a Move that needs review, so \"foldaway fix\" leaves it alone; "
      << review_resolve_hint(*move) << ".\n";
  return true;
}

}  // namespace

int fix_command(const std::filesystem::path& home, const RulesFile& rules, const std::string& file,
                Filesystem& filesystem, std::istream& in, std::ostream& out, std::ostream& err) {
  std::error_code error;
  const std::filesystem::path as_typed = std::filesystem::absolute(file, error).lexically_normal();
  SystemClock clock;
  const std::optional<FileState> state = filesystem.file_state(as_typed);
  if (error || as_typed.filename().empty() || !state) {
    err << "There is no file at " << display_path(as_typed, home) << ". \"foldaway fix\" takes one file.\n";
    return 1;
  }
  const std::filesystem::path path = as_typed.parent_path() / name_on_disk(filesystem, as_typed, *state);
  const std::string name = path.filename().string();

  // First look, before any question: recovery settles any Run that stopped part way (it may have moved this very
  // file), then the file is placed. The Lock is let go while the user answers, so a timer Run is not turned away
  // meanwhile; everything is looked at again once it is taken back.
  std::optional<LockedSession> first_look;
  Database* database = nullptr;
  bool recovered_needs_review = false;
  Found found;
  try {
    try {
      auto opened = LockedSession::open(home, LockedSession::IfNoRecord::open_only_if_exists,
                                        LockedSession::WhenHeld::refuse, filesystem, clock);
      if (auto* session = std::get_if<LockedSession>(&opened)) {
        first_look.emplace(std::move(*session));
        print_recovery(first_look->recovery(), home, out);
        recovered_needs_review = first_look->recovery().any_needs_review();
        database = &first_look->database();
      }
    } catch (const SessionError& e) {
      err << session_error_line(e, home) << "\n";
      return 1;
    }
    if (first_look) first_look->let_lock_go();
    if (refuse_if_held(filesystem, database, *state, path, home, err)) return 1;
    found = classify(filesystem, database, rules, path, *state);
  } catch (const DatabaseError& e) {
    err << "foldaway: " << printable(e.what()) << "; nothing was moved.\n";
    return 1;
  }
  switch (found.where) {
    case Found::Where::elsewhere:
      err << "foldaway did not move " << display_path(path, home)
          << ", and it is not in a Source folder, so \"foldaway fix\" leaves it alone. Move it yourself.\n";
      return 1;
    case Found::Where::moved_by_foldaway:
      out << printable(name) << " was moved by Run " << found.move->run_id << " (Rule \""
          << printable(found.move->rule_name) << "\") from " << display_path(found.move->original, home) << ".\n";
      break;
    case Found::Where::in_source:
      out << printable(name) << " is in the Source folder " << display_path(path.parent_path(), home) << ".\n";
      break;
  }

  const Planner planner = Planner::for_folder_check(filesystem, clock, home);
  out << "Where should it go? Type a folder starting with / or ~/ (nothing cancels): ";
  const std::string typed = read_answer(in, out);
  if (typed.empty()) {
    out << "Nothing was moved.\n";
    return 1;
  }
  const std::optional<std::filesystem::path> folder = folder_from(typed, home);
  if (!folder) {
    err << "\"" << printable(typed)
        << "\" is not a folder foldaway can use: type a full path starting with / or ~/, with no \"..\". Nothing "
           "was moved.\n";
    return 1;
  }
  if (const auto problem = folder_problem(filesystem, planner, rules, path, *folder)) {
    err << "Cannot move it to " << display_path(*folder, home) << ": " << printable(*problem)
        << ". Nothing was moved.\n";
    return 1;
  }

  // "From now on" only for an extension no hand-written Rule covers (a Learned rule for it could never fire), and
  // never for a file with no extension.
  const std::string extension = extension_of(name);
  bool learn = false;
  if (!extension.empty()) {
    std::optional<LearnedRule> same;
    try {
      if (database) same = enabled_rule_sending(*database, extension, *folder);
    } catch (const DatabaseError& e) {
      err << "foldaway: " << printable(e.what()) << "; nothing was moved.\n";
      return 1;
    }
    if (const Rule* covering = rule_covering(rules, extension)) {
      out << "Your rules.toml sends ." << printable(extension) << " to " << printable(covering->name)
          << ". Edit it to change that.\n";
    } else if (same) {
      out << describe_learned_rule(*same, home) << " already sends ." << printable(extension) << " files there.\n";
    } else {
      learn = ask_yes_no(in, out,
                         "From now on, move ." + printable(extension) + " files to " + display_path(*folder, home) +
                             "?");
    }
  }
  first_look.reset();
  database = nullptr;

  // Second look, under the Lock until the Move is recorded: the file must still be the one the user was asked about,
  // in the same place.
  std::optional<LockedSession> second_look;
  try {
    auto opened = LockedSession::open(home, LockedSession::IfNoRecord::create, LockedSession::WhenHeld::refuse,
                                      filesystem, clock);
    second_look.emplace(std::move(std::get<LockedSession>(opened)));
  } catch (const SessionError& e) {
    err << session_error_line(e, home) << "\n";
    return 1;
  }
  print_recovery(second_look->recovery(), home, out);
  database = &second_look->database();
  recovered_needs_review = recovered_needs_review || second_look->recovery().any_needs_review();
  FixOutcome outcome;
  try {
    const std::optional<FileState> now = filesystem.file_state(path);
    // Recovery may just have flagged this file (a Run stopped while the user answered).
    if (now && refuse_if_held(filesystem, database, *now, path, home, err)) return 1;
    const Found again = now ? classify(filesystem, database, rules, path, *now) : Found{};
    const bool same_move = again.move.has_value() == found.move.has_value() &&
                           (!found.move || again.move->id == found.move->id);
    if (now != state || again.where != found.where || !same_move) {
      err << printable(name) << " changed while you answered, so nothing was moved. Run \"foldaway fix\" again.\n";
      return 1;
    }
    if (const auto problem = folder_problem(filesystem, planner, rules, path, *folder)) {
      err << "Cannot move it to " << display_path(*folder, home) << ": " << printable(*problem)
          << ". Nothing was moved.\n";
      return 1;
    }
    FixRequest request{.source = path, .identity = *state, .folder = *folder, .put_back = std::nullopt,
                       .fixes = std::nullopt};
    if (found.move) {
      request.put_back = found.move->put_back;
      request.fixes = found.move->id;
    }
    outcome = Mover(filesystem, clock, planner, *database).fix(request);
  } catch (const DatabaseError& e) {
    // Only reading the record or saving the intent record can fail this way, before the file is touched.
    err << "foldaway: " << printable(e.what()) << "; nothing was moved.\n";
    return 1;
  }

  if (outcome.done) {
    out << "Moved " << display_path(path, home) << " -> " << display_path(outcome.destination, home) << "\n";
  } else if (outcome.needs_review) {
    out << printable(name) << ": needs review, " << printable(outcome.detail) << "; it may now be at "
        << display_path(outcome.destination, home) << "; " << review_resolve_hint(outcome.move_id) << "\n";
  } else if (outcome.skip) {
    out << printable(name) << ": left alone, " << describe(*outcome.skip);
    if (!outcome.detail.empty()) out << " (" << printable(outcome.detail) << ")";
    out << "\n";
  }
  if (!outcome.database_error.empty()) {
    err << "foldaway: stopped because the record could not be saved: " << printable(outcome.database_error)
        << (outcome.done ? ". The file did move.\n" : ". The file was not touched.\n");
    return 1;
  }
  if (!outcome.done) return 1;

  bool learned_ok = true;
  if (learn) {
    try {
      // Looked at again under the Lock: another fix may have added the same rule while the user answered. (The other
      // way round is left alone: if a rule that already sent the files here was turned off meanwhile, none is added,
      // because the user was never asked.)
      if (const std::optional<LearnedRule> same = enabled_rule_sending(*database, extension, *folder)) {
        out << describe_learned_rule(*same, home) << " already sends ." << printable(extension) << " files there.\n";
      } else {
        std::vector<LearnedRule> off;
        const std::int64_t id = database->add_learned_rule(extension, *folder, *outcome.run_id, clock.now(), off);
        const LearnedRule added{id, extension, *folder, true, *outcome.run_id};
        out << "Added " << describe_learned_rule(added, home) << ": from now on, idle ." << printable(extension)
            << " files that no Rule in your rules file matches go there. \"foldaway rules learned\" lists Learned "
               "rules.\n";
        print_switched_off(off, home, out);
      }
    } catch (const DatabaseError& e) {
      err << "foldaway: the Learned rule could not be saved: " << printable(e.what()) << ". The file did move.\n";
      learned_ok = false;
    }
  }
  out << "Receipt saved: \"foldaway log\" shows it; \"foldaway undo --run " << *outcome.run_id
      << "\" puts it back where foldaway first found it.\n";
  return learned_ok && !recovered_needs_review ? 0 : 1;
}

}  // namespace foldaway
