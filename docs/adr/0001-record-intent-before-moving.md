# Record intent before moving the file

A database transaction cannot cover a file move, so a crash between "move" and "save the record" would leave the disk and the history disagreeing. Every Move is saved in the planned state first, then the file is moved, then the Move is marked done; startup Recovery compares unfinished Moves with the real file locations and flags anything it cannot explain as needs-review. The alternative (move first, then log) is simpler but can silently lose the record of a move, which breaks undo and search history.

This protects against the program stopping; power-loss durability is not promised.

## Details settled in the spec review

All of a run's Moves are saved as planned in one transaction, then moved one by one and marked done in small batches, so recovery must always cope with "moved but not marked done". Recovery compares file identity, not just paths: a planned Move whose file is still at the original path and unchanged is marked failed and planned again by the next scan (never blindly retried); one whose file is at the destination and unchanged is marked done; anything else is needs-review. Recovery runs first in every command that changes files.
