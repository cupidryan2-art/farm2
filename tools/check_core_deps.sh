#!/bin/sh
# Fails if anything under core/ includes raylib, another engine/graphics header, or the view/app layers,
# or if core/board and core/parking include each other.
# Usage: tools/check_core_deps.sh [core_dir]
CORE_DIR="${1:-$(dirname "$0")/../core}"
PATTERN='^[[:space:]]*#[[:space:]]*include[[:space:]]*[<"](raylib|raymath|rlgl|raygui|rcamera|GLFW/|GL/|OpenGL/|SDL|cocos|view/|app/)'
HITS=$(grep -rnE "$PATTERN" "$CORE_DIR" --include='*.h' --include='*.hpp' --include='*.cpp' --include='*.cc' 2>/dev/null)
if [ -n "$HITS" ]; then
  echo "core/ must stay engine-free (CLAUDE.md rule 1). Offending includes:"
  echo "$HITS"
  exit 1
fi
# The two halves of the screen are independent modules (docs/ARCHITECTURE.md "上下区域可独立复用"):
# the ring board (core/board) and the parking lot (core/parking) never include each other;
# RuleEngine (core/game) is the only place that combines them.
INC='^[[:space:]]*#[[:space:]]*include[[:space:]]*"'
BOARD_HITS=$(grep -rnE "${INC}core/parking/" "$CORE_DIR/board" 2>/dev/null)
PARKING_HITS=$(grep -rnE "${INC}core/board/" "$CORE_DIR/parking" 2>/dev/null)
if [ -n "$BOARD_HITS$PARKING_HITS" ]; then
  echo "core/board and core/parking must not include each other. Offending includes:"
  [ -n "$BOARD_HITS" ] && echo "$BOARD_HITS"
  [ -n "$PARKING_HITS" ] && echo "$PARKING_HITS"
  exit 1
fi
echo "core/ is engine-free: no raylib / engine / view includes found in $CORE_DIR"
echo "core/board and core/parking are independent: neither includes the other"
exit 0
