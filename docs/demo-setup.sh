# Sourced by docs/demo.tape before recording; not meant to be run on its own.
# Makes a throwaway home folder under /private/tmp with a demo rules file and a fake Downloads folder, so the
# recording never touches your real home, Downloads or foldaway database.
# FOLDAWAY_BIN picks the binary to record (default: build-release/foldaway, built as in the README).

repo=$(pwd)
bin=${FOLDAWAY_BIN:-$repo/build-release/foldaway}
if [ ! -x "$bin" ]; then
  echo "No foldaway binary at $bin: build it first (see README, Build from source) or set FOLDAWAY_BIN." >&2
  return 1
fi

export HOME=$(mktemp -d /private/tmp/foldaway-demo.XXXXXX)
mkdir -p "$HOME/bin" "$HOME/Downloads" "$HOME/.config/foldaway"
ln -s "$bin" "$HOME/bin/foldaway"
export PATH="$HOME/bin:$PATH"

cat > "$HOME/.config/foldaway/rules.toml" <<'RULES'
idle_hours = 0   # demo only: move files at once instead of after 24 hours

[[rule]]
name = "Installers"
destination = "~/Downloads/Installers"
extensions = ["dmg", "pkg"]

[[rule]]
name = "PDFs"
destination = "~/Documents/PDFs"
extensions = ["pdf"]

[[rule]]
name = "Screenshots"
destination = "~/Pictures/Screenshots"
name_glob = "Screenshot*"
extensions = ["png"]

[[rule]]
name = "Archives"
destination = "~/Downloads/Archives"
extensions = ["zip"]
RULES

cd "$HOME/Downloads"
printf '%%PDF-1.4\n' > lecture-notes.pdf
printf 'PNG\n' > "Screenshot 2026-12-05.png"
printf 'PK\n' > photos.zip
printf 'xar!\n' > Zoom.pkg
printf 'buy milk\n' > todo.txt
cd "$HOME"
export PS1='$ '
