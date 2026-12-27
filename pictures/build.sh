#!/bin/sh
# Draws everything the sketch needs: assets, font.h, page.h, talk.h, festivals.h and addons.h.   sh build.sh [WORK_DIR]
# It uses your own files from mine/ if there are any, else the sample. SAMPLE=1 always takes the sample.
set -e
[ -z "$ADDONS" ] || { ADDONS="$(cd "$(dirname "$ADDONS")" && pwd)/$(basename "$ADDONS")"; export ADDONS; }
cd "$(dirname "$0")"; W="${1:-/tmp/tinyou-pictures}"; mkdir -p "$W/frames"
[ -f "$W/cards/setup.rgb" ] || { node cards.js "$W/cards"; python3 -c "
import glob, sys
from PIL import Image
for f in glob.glob(sys.argv[1] + '/*.png'): open(f[:-3] + 'rgb', 'wb').write(Image.open(f).convert('RGB').tobytes())" "$W/cards"; }
python3 puppet.py "$W/frames" room.png
python3 pack.py "$W/frames" "$W/cards" ../board/Tinyou
python3 page.py "$W/frames/wave_014.rgb" ../board/Tinyou/page.h
python3 font.py fredoka-600.ttf ../board/Tinyou/font.h
