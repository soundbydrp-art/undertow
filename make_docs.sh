#!/bin/sh
# The GitHub Pages site in docs/ (Settings > Pages: main, /docs) before there is a release: the front page
# (app/site/preview.md), the browser emulator, the manual, the screen reader's words and the audio tour (already in
# docs/audio). A release's site, with the installer, comes from base/tools/make_site.py instead.
#   ./make_docs.sh [VERSION]   (VERSION: the emulator shows it, as a release's does: 0.1-beta; without it, DEV.
#                               Needs Emscripten for the emulator; Ubuntu's emcc 3.1.6 needs a shim named emcc first
#                               on PATH that turns -sSTACK_SIZE= into -sTOTAL_STACK=)
# A release's site (.github/workflows/site.yml) takes its emulator and words from docs/ as this leaves them.
set -e
cd "$(dirname "$0")"
if [ -n "${1:-}" ]; then
    python3 base/tools/build.py app --web --release "$1"
else
    python3 base/tools/build.py app --web
fi
python3 base/tools/build.py app --host
app/build/host/undertow_host app/tests/screens.txt app/docs/img >/dev/null
rm -f app/docs/img/midi_out.txt
python3 -I -c 'import sys; from PIL import Image
for f in sys.argv[1:]: Image.open(f).save(f, optimize=True)' app/docs/img/*.png    # (the simulator writes them unpacked)
rm -rf docs/emu docs/manual docs/fonts docs/words docs/index.html
mkdir -p docs/emu docs/manual
cp -R app/build/emu/. docs/emu/
rm -rf docs/emu/o2 docs/emu/web
cp -R base/web/fonts docs/fonts
cp -R app/web/words docs/words
cp -R app/docs/img docs/manual/img
repo=https://github.com/soundbydrp-art/undertow
tag="a Reese bass, from classic to filthy"
python3 base/tools/manual_html.py app/docs/MANUAL.md docs/manual/index.html --name UNDERTOW --repo "$repo" --tagline "$tag"
python3 base/tools/manual_html.py app/site/preview.md docs/index.html --name UNDERTOW --repo "$repo" --tagline "$tag" --home
# (no installer before a release: the pages' Install link goes)
for f in docs/index.html docs/manual/index.html; do
    python3 -I -c 'import re, sys; p = sys.argv[1]; s = open(p).read(); open(p, "w").write(re.sub(r"<a href=\"(\.\./)?install/\"[^>]*>Install</a>\s*", "", s))' "$f"
done
touch docs/.nojekyll
echo "docs/: index.html, emu/, manual/, words/, fonts/, audio/"
