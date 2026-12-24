#include "tidying_fix.hpp"

#include <algorithm>
#include <system_error>
#include <utility>
#include <variant>

#include "journal.hpp"
#include "paths.hpp"
#include "planner.hpp"
#include "record.hpp"
#include "rule_engine.hpp"
#include "text.hpp"

namespace foldaway {

namespace {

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

// Where the file is: moved_by_foldaway (with the Move), in_source or elsewhere. Throws DatabaseError.
FixLook::Ended place(const Filesystem& filesystem, const std::optional<Record>& record, const RulesFile& rules,
                     const std::filesystem::path& path, const FileState& state, std::optional<MoveOfFile>& move) {
  move.reset();
  if (record) {
    move = record->move_that_left_it_here(filesystem, path, state);
    if (move) return FixLook::Ended::moved_by_foldaway;
  }
  const std::optional<FolderIdentity> folder = filesystem.folder_identity(path.parent_path());
  if (folder) {
    for (const std::filesystem::path& source : rules.sources) {
      if (filesystem.folder_identity(source) == folder) return FixLook::Ended::in_source;
    }
  }
  return FixLook::Ended::elsewhere;
}

// The needs-review Move (not yet resolved) holding this very file, if any: recovery could not tell what became of
// it, so nothing is done with the file until a person looks (ticket 11). Throws DatabaseError.
std::optional<std::int64_t> held_for_review(const Filesystem& filesystem, const std::optional<Record>& record,
                                            const FileState& state) {
  if (!record) return std::nullopt;
  for (const ReviewHold& hold : record->holds()) {
    if (same_file(filesystem.file_state(hold.path), state)) return hold.move_id;
  }
  return std::nullopt;
}

// The files a bare name may mean, after Recovery: each file in a Source folder with that name, and each file foldaway
// moved (a story found by why's lookup) that is still where a done Move left it, whatever name it has there (a
// collision may have renamed it). In the order people read names, Source folders first for the same name. One file
// reached twice (a moved file put back into its Source folder) is listed once. A Source folder that cannot be read is
// added to unread. Throws DatabaseError.
std::vector<std::filesystem::path> files_named(const Filesystem& filesystem, const std::optional<Record>& record,
                                               const RulesFile& rules, const FileLookup& lookup,
                                               std::vector<SourceProblem>& unread) {
  std::vector<std::filesystem::path> found;
  std::vector<FileState> seen;
  const auto add = [&](const std::filesystem::path& path, const FileState& state) {
    for (const FileState& other : seen) {
      if (same_file(other, state)) return;
    }
    seen.push_back(state);
    found.push_back(path);
  };
  for (const std::filesystem::path& source : rules.sources) {
    const FolderListing listing = filesystem.list_folder(source);
    if (listing.error) unread.push_back({source, listing.error});
    for (const FolderEntry& entry : listing.entries) {
      const std::filesystem::path path = source / entry.name;
      if (entry.kind != EntryKind::regular_file || !lookup.matches(path)) continue;
      if (const std::optional<FileState> state = filesystem.file_state(path)) add(path, *state);
    }
  }
  if (record) {
    for (const FileStory& story : record->file_stories(lookup)) {
      for (const StoryMove& step : story) {
        const std::filesystem::path& path = step.move.destination;
        const std::optional<FileState> state = filesystem.file_state(path);
        if (state && record->move_that_left_it_here(filesystem, path, *state)) add(path, *state);
      }
    }
  }
  std::ranges::stable_sort(found, {}, [](const std::filesystem::path& p) {
    return name_order_key(p.filename().string());
  });
  return found;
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

// The enabled Learned rule among rules that sends extension to folder, if any.
std::optional<LearnedRule> rule_sending(const std::vector<LearnedRule>& rules, const std::string& extension,
                                        const std::filesystem::path& folder) {
  for (const LearnedRule& rule : rules) {
    if (rule.enabled && rule.extension == extension && rule.destination == folder) return rule;
  }
  return std::nullopt;
}

}  // namespace

namespace tidying {

FixLook fix_look(const std::filesystem::path& home, const Rules& rules, const std::string& file,
                 Filesystem& filesystem, const Clock& clock) {
  FixLook look;
  std::error_code error;
  const std::filesystem::path as_typed = std::filesystem::absolute(file, error).lexically_normal();
  look.path = as_typed;
  std::optional<FileState> state = filesystem.file_state(as_typed);
  if (error || as_typed.filename().empty()) state.reset();
  // A bare name not in the working folder is looked for once Recovery has run (it may move that very file).
  const FileLookup lookup = FileLookup::typed(file, home);
  // Something else by that name here (a folder, a link) is what was named, so no other file is looked for.
  const bool not_a_file = !state && filesystem.exists(as_typed);
  if (!state && (not_a_file || !lookup.is_bare_name())) {
    look.ended = not_a_file ? FixLook::Ended::not_a_file : FixLook::Ended::no_file;
    return look;
  }

  // Recovery settles any Run that stopped part way (it may have moved this very file), then the file is placed. The
  // Lock is let go when the Session ends, before the questions.
  std::optional<LockedSession> session;
  try {
    auto opened = LockedSession::open(home, LockedSession::IfNoRecord::open_only_if_exists,
                                      LockedSession::WhenHeld::refuse, filesystem, clock);
    if (auto* open = std::get_if<LockedSession>(&opened)) {
      session.emplace(std::move(*open));
      look.recovery = session->recovery();
    }
  } catch (const SessionError& e) {
    look.ended = FixLook::Ended::session_failed;
    look.session_error = e;
    return look;
  }
  std::optional<Record> record;
  if (session) record.emplace(session->record());
  try {
    if (!state) {
      std::vector<std::filesystem::path> found =
          files_named(filesystem, record, rules.file(), lookup, look.source_problems);
      if (found.size() > 1 || !look.source_problems.empty()) {
        look.ended = found.size() > 1 ? FixLook::Ended::several_matches : FixLook::Ended::source_unread;
        look.matches = std::move(found);
        return look;
      }
      if (found.empty() || !(state = filesystem.file_state(found.front()))) {
        look.ended = FixLook::Ended::no_match;
        return look;
      }
      look.path = found.front();
    }
    look.path = look.path.parent_path() / name_on_disk(filesystem, look.path, *state);
    look.identity = *state;
    if (const std::optional<std::int64_t> move = held_for_review(filesystem, record, *state)) {
      look.ended = FixLook::Ended::held_for_review;
      look.held_by = *move;
      return look;
    }
    look.ended = place(filesystem, record, rules.file(), look.path, *state, look.move);
    if (!look.may_ask()) return look;
    look.extension = extension_of(look.path.filename().string());
    if (record && !look.extension.empty()) {
      try {
        for (const LearnedRule& rule : record->enabled_learned_rules()) {
          if (rule.extension == look.extension) look.learned_for_extension.push_back(rule);
        }
      } catch (const DatabaseError& e) {
        look.learned_error = e.what();
      }
    }
  } catch (const DatabaseError& e) {
    look.ended = FixLook::Ended::record_unreadable;
    look.database_error = e.what();
    look.move.reset();
  }
  return look;
}

FixFolder fix_folder(const std::filesystem::path& home, const Rules& rules, const FixLook& look,
                     const std::string& typed, const Filesystem& filesystem, const Clock& clock) {
  FixFolder answer;
  const std::optional<std::filesystem::path> folder = folder_from(typed, home);
  if (!folder) return answer;
  answer.folder = *folder;
  answer.problem =
      Planner::fix_folder_problem(filesystem, clock, home, rules.file(), look.path, *folder, answer.detail);
  if (answer.problem) {
    answer.ended = FixFolder::Ended::cannot_go_there;
    return answer;
  }
  answer.ended = FixFolder::Ended::usable;
  if (look.extension.empty()) return answer;
  if (look.learned_error) {
    answer.ended = FixFolder::Ended::record_unreadable;
    answer.database_error = *look.learned_error;
    return answer;
  }
  if (const Rule* covering = rule_covering(rules.file(), look.extension)) {
    answer.offer = FixFolder::Offer::rules_file_covers;
    answer.covering_rule = covering->name;
  } else if (std::optional<LearnedRule> same = rule_sending(look.learned_for_extension, look.extension, *folder)) {
    answer.offer = FixFolder::Offer::learned_rule_sends;
    answer.learned = std::move(same);
  } else {
    answer.offer = FixFolder::Offer::ask;
  }
  return answer;
}

FixReport fix(const std::filesystem::path& home, const Rules& rules, const FixLook& look,
              const std::filesystem::path& folder, bool learn, Filesystem& filesystem, const Clock& clock) {
  FixReport report;
  report.path = look.path;

  // Under the Lock until the Move is recorded: the file must still be the one the user was asked about, in the same
  // place.
  std::optional<LockedSession> session;
  try {
    auto opened = LockedSession::open(home, LockedSession::IfNoRecord::create, LockedSession::WhenHeld::refuse,
                                      filesystem, clock);
    session.emplace(std::move(std::get<LockedSession>(opened)));
  } catch (const SessionError& e) {
    report.ended = FixReport::Ended::session_failed;
    report.session_error = e;
    return report;
  }
  report.recovery = session->recovery();
  Record record = session->record();
  const std::optional<Record> maybe_record = record;
  try {
    const std::optional<FileState> now = filesystem.file_state(look.path);
    // Recovery may just have flagged this file (a Run stopped while the user answered).
    if (now) {
      if (const std::optional<std::int64_t> move = held_for_review(filesystem, maybe_record, *now)) {
        report.ended = FixReport::Ended::held_for_review;
        report.held_by = *move;
        return report;
      }
    }
    std::optional<MoveOfFile> move;
    const FixLook::Ended again =
        now ? place(filesystem, maybe_record, rules.file(), look.path, *now, move) : FixLook::Ended::elsewhere;
    const bool same_move = move.has_value() == look.move.has_value() && (!look.move || move->id == look.move->id);
    if (now != look.identity || again != look.ended || !same_move) {
      report.ended = FixReport::Ended::changed_while_answered;
      return report;
    }
    report.problem =
        Planner::fix_folder_problem(filesystem, clock, home, rules.file(), look.path, folder, report.detail);
    if (report.problem) {
      report.ended = FixReport::Ended::cannot_go_there;
      return report;
    }
    // The Move it fixes (the one just checked to be look.move) is worked out again by the Mover, under this Lock.
    report.outcome =
        session->mover().fix(FixRequest{.source = look.path, .identity = look.identity, .folder = folder});
  } catch (const DatabaseError& e) {
    // Only reading the record or saving the intent record can fail this way, before the file is touched.
    report.ended = FixReport::Ended::record_unreadable;
    report.database_error = e.what();
    return report;
  }
  report.ended = FixReport::Ended::tried;
  if (!learn || !report.outcome.done || !report.outcome.database_error.empty()) return report;

  try {
    // Looked at again under the Lock: another fix may have added the same rule while the user answered. (The other
    // way round is left alone: if a rule that already sent the files here was turned off meanwhile, none is added,
    // because the user was never asked.)
    if (std::optional<LearnedRule> same = rule_sending(record.enabled_learned_rules(), look.extension, folder)) {
      report.learning = FixReport::Learning::already_sent;
      report.learned_rule = std::move(same);
    } else {
      LearnedRuleAdded saved = record.add_learned_rule(look.extension, folder, *report.outcome.run_id, clock.now());
      report.learning = FixReport::Learning::added;
      report.learned_rule = LearnedRule{saved.id, look.extension, folder, true, *report.outcome.run_id};
      report.switched_off = std::move(saved.switched_off);
    }
  } catch (const DatabaseError& e) {
    report.learning = FixReport::Learning::not_saved;
    report.learning_error = e.what();
  }
  return report;
}

}  // namespace tidying
}  // namespace foldaway
