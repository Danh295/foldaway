# 02: Rules file and `rules check`

**What to build:** A user can write named sorting rules in a TOML file and run `rules check` to learn whether the file is valid. The first matching rule wins. A default rules file is created if none exists. The pure rule matching is tested directly.

**Blocked by:** 01 Walking skeleton

**Status:** done

- [x] Rules are read from the rules file location in the spec; sources default to Downloads; a default file is created on first use.
- [x] Predicates: extension, name glob, size (the age condition was replaced by `idle_hours` per rule and top level, ADR 0006); the first matching rule in file order wins; ties are decided only by order.
- [x] `rules check` reports unknown fields, duplicate rule names, a missing destination, a destination that is not absolute or `~/`-based, and any `..`, each with the rule name and line where possible; exits non-zero on any error.
- [x] RuleEngine is pure (file details in, destination or no-match out) and has direct unit tests covering order, each predicate, and boundary values.
- [x] Glossary words (Rule, Source folder) are used in all output.
- [x] The test harness points the program's home folder at the sandbox (so the rules file location and a default file land inside the sandbox, never in the real home folder); a test proves a run never touches the real home.

## Outcome (recorded 2026-12-06)

Built in commits dc704b9 (rules file, `rules check`, default rules, harness HOME override) and fab6436 (RuleEngine `first_matching_rule` with unit tests); the Status line was never updated at the time. Tests: `tests/rule_engine_test.cpp` (15) and `tests/rules_check_test.cpp` (14, including `RulesCheck.NeverTouchesTheRealHomeFolder`). Later tickets (03, 06) added more `rules check` refusals.
