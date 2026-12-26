#!/bin/zsh
# Build all ten heroes in parallel, then validate. Usage: ./build_all.sh [ids...]
cd "${0:A:h}"
BLENDER=${BLENDER:-/Applications/Blender.app/Contents/MacOS/Blender}
ids=(${@:-brakka nyx cinder9 odessa thorne volta grimshaw kitsura pip seraph})
[[ $# -eq 0 ]] && ids=(brakka nyx cinder9 odessa thorne volta grimshaw kitsura pip seraph)
for h in $ids; do
  $BLENDER -b --factory-startup -P build.py -- $h 2>&1 | grep -E "BUILT|Error|Traceback|line " &
done
wait
python3 validate.py $ids
