# 02: Rules file and `rules check`

**What to build:** A user can write named sorting rules in a TOML file and run `rules check` to learn whether the file is valid. The first matching rule wins. A default rules file is created if none exists. The pure rule matching is tested directly.

**Blocked by:** 01 Walking skeleton

**Status:** ready-for-agent

- [ ] Rules are read from the rules file location in the spec; sources default to Downloads; a default file is created on first use.
- [ ] Predicates: extension, name glob, size (the age condition was replaced by `idle_hours` per rule and top level, ADR 0006); the first matching rule in file order wins; ties are decided only by order.
- [ ] `rules check` reports unknown fields, duplicate rule names, a missing destination, a destination that is not absolute or `~/`-based, and any `..`, each with the rule name and line where possible; exits non-zero on any error.
- [ ] RuleEngine is pure (file details in, destination or no-match out) and has direct unit tests covering order, each predicate, and boundary values.
- [ ] Glossary words (Rule, Source folder) are used in all output.
- [ ] The test harness points the program's home folder at the sandbox (so the rules file location and a default file land inside the sandbox, never in the real home folder); a test proves a run never touches the real home.
