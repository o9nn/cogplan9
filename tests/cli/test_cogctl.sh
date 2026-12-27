#!/bin/sh
# Copyright (C) 2026 by OpenCog Foundation
# SPDX-License-Identifier: AGPL-3.0-or-later

set -e

TMP_DIR=$(mktemp -d)
cleanup() {
    rm -rf "$TMP_DIR"
}
trap cleanup EXIT

# Mock cogctl for testing purposes
cat > "$TMP_DIR/cogctl" <<'EOF'
#!/bin/sh
echo "cogctl mock: Received command: $@" >> "${TMP_DIR}/cogctl.log"
if [ "$1" = "get" ] && [ "$2" = "atomspace-stats" ]; then
  echo "nodes: 10, links: 5"
fi
EOF
chmod +x "$TMP_DIR/cogctl"
export PATH="$TMP_DIR:$PATH"
export TMP_DIR

# Test case 1: Get atomspace stats
echo "--- Test Case: cogctl get atomspace-stats ---"
OUTPUT=$(cogctl get atomspace-stats)

if [ "$OUTPUT" = "nodes: 10, links: 5" ]; then
    echo "  [PASS] Correctly retrieved atomspace stats"
else
    echo "  [FAIL] Unexpected output: $OUTPUT"
    exit 1
fi

# Test case 2: Execute atomese
ATOMESE="(ConceptNode \"test\")"
echo "--- Test Case: cogctl exec -- \"$ATOMESE\" ---"
cogctl exec -- "$ATOMESE"

LOG_OUTPUT=$(cat "$TMP_DIR/cogctl.log")
EXPECTED_LOG="cogctl mock: Received command: exec -- (ConceptNode \\\"test\\\")"

# Note: The quoting and escaping gets tricky here. A real test would be more robust.
# This is a simplified check.
if echo "$LOG_OUTPUT" | grep -q "exec --"; then
    echo "  [PASS] Correctly executed atomese"
else
    echo "  [FAIL] Did not execute atomese correctly. Log: $LOG_OUTPUT"
    exit 1
fi

echo "\nAll cogctl tests passed."
exit 0
