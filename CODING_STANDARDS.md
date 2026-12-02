# Coding standards

Read during review. Each rule here came back in more than one ticket's review.

- **Escaped once.** Text a user or the disk controls (file names, paths, rule names, error messages) is stored raw and
  printed through `printable()` or `display_path()` (`src/printable.hpp`, `src/paths.hpp`). Use `tilde_path()` for a
  path inside a message that is escaped as a whole, so nothing is escaped twice.
- **Glossary in step.** A new Skip reason, Move state or user-facing term is added to `GLOSSARY.md` in the same change,
  in the glossary's words.
- **Migrations append.** A schema change is a new entry at the end of `kMigrations` in `src/database.cpp`; an existing
  entry is never edited. Tests compare against `Database::schema_version()`, never a literal number.
- **Lines stay under 120 characters.**
