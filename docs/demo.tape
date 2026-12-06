# The README's terminal demo. Re-record from the repository root after building build-release/foldaway:
#   vhs docs/demo.tape
# docs/demo-setup.sh makes a throwaway home folder under /private/tmp, so your own files are never touched.

Output docs/demo.gif

Set Shell "bash"
Set FontSize 15
Set Width 1100
Set Height 400
Set Padding 16
Set Framerate 12
Set TypingSpeed 40ms
Set Theme "Builtin Dark"

Hide
Type "source docs/demo-setup.sh && clear"
Enter
Sleep 500ms
Show

Type "ls ~/Downloads"
Enter
Sleep 2s

Type "foldaway run"
Enter
Wait+Screen /Receipt saved/
Sleep 4s

Hide
Type "clear"
Enter
Sleep 300ms
Show
Type "foldaway log"
Enter
Sleep 5s

Hide
Type "clear"
Enter
Sleep 300ms
Show
Type "foldaway undo"
Enter
Wait+Screen /Recorded as Run/
Sleep 4s

Hide
Type "clear"
Enter
Sleep 300ms
Show
Type "foldaway fix ~/Downloads/todo.txt"
Enter
Wait+Screen /nothing cancels/
Sleep 1s
Type "~/Documents/Notes"
Enter
Wait+Screen /y\/N/
Sleep 1s
Type "y"
Enter
Wait+Screen /undo --run/
Sleep 5s
