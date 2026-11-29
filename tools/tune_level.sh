#!/bin/zsh
# Difficulty tuning by candidate selection (D18): for one level, try generator seeds, bake each
# lot and measure the heuristic+1 fail rate (the difficulty target, D18 / D27: mistap P = 0)
# with farm_sim. Prints one line per seed; pick the seed whose rate is in the target band, put it
# in assets/levels/<id>.json, re-bake.
#   tools/tune_level.sh L3 30300 30340 200      (level, first seed, last seed, games per seed)
# The level file is restored afterwards (only the printed table is the output). Different levels
# may be tuned at the same time (per-level backup files).
set -e
cd "$(dirname "$0")/.."
level=$1 from=$2 to=$3 games=${4:-200}
sim=./build/tools/farm_sim
cfg=assets/levels/$level.json lot=assets/levels/$level.lot.json
bak=${TMPDIR:-/tmp}/farm2_tune_$level
cp $cfg $bak.cfg.json; cp $lot $bak.lot.json 2>/dev/null || true
trap 'cp $bak.cfg.json $cfg; cp $bak.lot.json $lot 2>/dev/null || true' EXIT
for seed in $(seq $from $to); do
  python3 -c "import json,sys;d=json.load(open('$cfg'));d['seed']=$seed;json.dump(d,open('$cfg','w'),ensure_ascii=False,indent=2)"
  if ! $sim --bake-lot $level >/dev/null 2>&1; then echo "seed $seed  bake failed"; continue; fi
  r=$($sim --level $level --random $games --policy heuristic+1 2>&1 | grep -E '^heuristic' | sed -E 's/.*fail ([0-9.]+)%.*/\1/')
  echo "seed $seed  heuristic+1 fail %: $r"
done
