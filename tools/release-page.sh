#!/usr/bin/env bash
# The GitHub release page for a tag, on stdout: what changed, GitHub's list of changes since the last release,
# then how to install and update.   tools/release-page.sh v0.3.0 dist/notes.md
set -euo pipefail
TAG=${1:?usage: release-page.sh <tag> <notes.md>}
NOTES=${2:?usage: release-page.sh <tag> <notes.md>}
REPO=${GH_REPO:-sinhong2011/ashlardisplay}
VER=${TAG#v}
EXE=AshlarDisplay-$VER-win-x64.exe
ARM=AshlarDisplay-$VER-win-arm64.exe
BASE=https://github.com/$REPO/releases/download/$TAG

sed 's/^### /## /' "$NOTES"
PREV=$(gh api "repos/$REPO/releases/latest" --jq .tag_name 2>/dev/null || true)  # this one is not published yet
if [[ -n $PREV && $PREV != "$TAG" ]] && LIST=$(gh api "repos/$REPO/releases/generate-notes" -f "tag_name=$TAG" -f "previous_tag_name=$PREV" --jq .body 2>/dev/null) && [[ -n $LIST ]]; then
  printf '\n%s\n' "$LIST"
else
  echo "warning: GitHub could not list the changes for $TAG" >&2
fi
cat <<EOF

---

**Install:** \`winget install sinhong2011.AshlarDisplay\`, or \`scoop bucket add sinhong2011 https://github.com/sinhong2011/scoop-bucket\` then \`scoop install ashlardisplay\`. You can also download [$EXE]($BASE/$EXE) on 64-bit Intel or AMD, or [$ARM]($BASE/$ARM) on Windows on ARM, put it in a folder of its own and open it. There is no installer.
**Update:** \`winget upgrade sinhong2011.AshlarDisplay\`, \`scoop update ashlardisplay\`, or Settings › Updates › Check now. Installed plugins update with the app.
**Plugins:** Settings › Plugins › Install. LG TV and RAM lights come from this release; there is no need to download them by hand.
Requires 64-bit Windows 11, including Windows on ARM. The program is not code-signed, so SmartScreen may warn the first time. Checksums are in [SHA256SUMS.txt]($BASE/SHA256SUMS.txt).
EOF
