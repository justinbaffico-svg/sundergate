#!/bin/zsh
# Render the review sheets into sheets/ as JPEG.
cd "${0:A:h}"
B=${BLENDER:-/Applications/Blender.app/Contents/MacOS/Blender}
T=$(mktemp -d); mkdir -p sheets
r() { o=$1; m=$2; shift 2; $B -b --factory-startup -P render.py -- $m $T/$o.png "$@" >/dev/null 2>&1 && sips -s format jpeg -s formatOptions 82 $T/$o.png --out sheets/$o.jpg >/dev/null; }
r lineup_front lineup & r lineup_back lineup --view=game & r lineup_silhouette silhouette & r lineup_game_size small --view=game & wait
for h in brakka nyx cinder9 odessa thorne volta grimshaw kitsura pip seraph; do
  r ${h}_turn turn $h --size=600 & r ${h}_action act $h --size=420 --cols=4 --zoom=1.1 & 
  [[ $h == odessa || $h == kitsura ]] && wait
done
wait; rm -rf $T; ls sheets
