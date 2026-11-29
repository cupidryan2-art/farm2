#!/bin/sh
# Fails if anything under core/ includes raylib, another engine/graphics header, or the view/app layers.
# Usage: tools/check_core_deps.sh [core_dir]
CORE_DIR="${1:-$(dirname "$0")/../core}"
PATTERN='^[[:space:]]*#[[:space:]]*include[[:space:]]*[<"](raylib|raymath|rlgl|raygui|rcamera|GLFW/|GL/|OpenGL/|SDL|cocos|view/|app/)'
HITS=$(grep -rnE "$PATTERN" "$CORE_DIR" --include='*.h' --include='*.hpp' --include='*.cpp' --include='*.cc' 2>/dev/null)
if [ -n "$HITS" ]; then
  echo "core/ must stay engine-free (CLAUDE.md rule 1). Offending includes:"
  echo "$HITS"
  exit 1
fi
echo "core/ is engine-free: no raylib / engine / view includes found in $CORE_DIR"
exit 0
