# Target terminal Mac users first; "leave it running" is the headline

Research (`docs/research/06-differentiation.md`) found that no built-in on macOS, Windows or Linux, and none of eight third-party sorters, documents repairing a half-finished move after a crash, so that is the proof behind the product. We therefore aim the first release at real terminal-comfortable Mac users, with interviewers as the second audience, and lead with the outcome: "the Downloads sorter you can leave running: it waits for downloads, tells you why it moved each file, and can undo any run, even after a crash." Language stays C++ and the platform macOS only.

This replaces the audience and scope parts of [ADR 0003](0003-differentiate-on-demonstrated-trust.md); its principle of competing on demonstrated behaviour, with no AI sorting and no unmeasured speed claims, still stands.

## Consequences

- `watch` becomes part of the core product, not an optional milestone. The saved-position experiment and `dupes` are stretch goals.
- Installation is part of v1: a Homebrew tap, and a launchd recipe through the formula's service block so `brew services` works.
- The budget grows from about 40 to about 60 hours, and 2-3 real users see a dry run and `undo` after the move-and-undo milestone, before `watch` is built.
- The project is renamed Tidemark and released under the MIT license.
