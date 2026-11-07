# Same-disk moves only, using a rename that refuses to overwrite

Version 1 moves files only within one disk, using macOS's exclusive rename so an existing file is never replaced; moves to another disk are skipped with a reason. A cross-disk move is copy-then-delete, which would break the "never delete" rule and need a second recovery protocol. Copy-and-keep-source was considered and deferred.
