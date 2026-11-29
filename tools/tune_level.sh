#!/bin/zsh
# Difficulty tuning by candidate selection (D18): for one level, try generator seeds, bake each
# lot and measure the heuristic / heuristic+1 fail rates with farm_sim. Prints one line per seed;
# pick the seed whose rate is in the target band, put it in assets/levels/<id>.json, re-bake.
#   tools/tune_level.sh L3 30300 30340 200      (level, first seed, last seed, games per seed)
# The level file is restored afterwards (only the printed table is the output).
set -e
cd "$(dirname "$0")/.."
level=$1 from=$2 to=$3 games=${4:-200}
sim=./build/tools/farm_sim
cfg=assets/levels/$level.json lot=assets/levels/$level.lot.json
cp $cfg /tmp/farm2_tune_cfg.json; cp $lot /tmp/farm2_tune_lot.json 2>/dev/null || true
trap 'cp /tmp/farm2_tune_cfg.json $cfg; cp /tmp/farm2_tune_lot.json $lot 2>/dev/null || true' EXIT
for seed in $(seq $from $to); do
  python3 -c "import json,sys;d=json.load(open('$cfg'));d['seed']=$seed;json.dump(d,open('$cfg','w'),ensure_ascii=False,indent=2)"
  $sim --bake-lot $level >/dev/null
  r=$($sim --level $level --random $games 2>&1 | grep -E '^heuristic' | sed -E 's/.*fail ([0-9.]+)%.*/\1/' | tr '\n' ' ')
  echo "seed $seed  heuristic / heuristic+1 fail %: $r"
done
