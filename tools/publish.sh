#!/bin/bash
# Copies the public part of this workspace into a separate git repository and commits it. Working notes, game shaders,
# screenshots and this workspace's history are never published. It refuses to commit if a check fails.
# usage: tools/publish.sh <public_repo_dir> <github_owner> [commit message]     (push it yourself afterwards)
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"; cd "$ROOT"
OUT=${1:?public repo dir}; OWNER=${2:?github owner}; MSG=${3:-Update}
[ -z "$(git status --porcelain)" ] || { echo "error: commit your changes first"; exit 1; }
[ -d "$OUT/.git" ] || git init -q -b main "$OUT"
find "$OUT" -mindepth 1 -maxdepth 1 ! -name .git -exec rm -rf {} +
git ls-files -z README.md REQUIREMENTS.md LICENSES.md LICENSE-MIT LICENSE-APACHE LICENSE-LGPL-2.1 LICENSE_ANALYSIS.md \
    ARCHITECTURE.md BENCHMARKS.md KNOWN_ISSUES.md CHANGELOG.md UPSTREAM_LOCK.json .gitignore patches tests tools ':!*.dxbc' |
    COPYFILE_DISABLE=1 tar --null -T - -cf - | tar -xf - -C "$OUT"
sed -i '' "s|github.com/OWNER/|github.com/$OWNER/|" "$OUT/README.md"
bad=0
if grep -rnIE '/Users/[a-z]|[A-Za-z0-9._%+-]+@(gmail|icloud|hotmail|outlook|yahoo)\.|gh[pousr]_[A-Za-z0-9]{20}|PRIVATE KEY-' "$OUT" --exclude-dir=.git --exclude=publish.sh; then bad=1; fi
if find "$OUT" -path "$OUT/.git" -prune -o -type f -print | grep -iE '\.(dll|exe|dxbc|cso|dxil|cpk|xfbin|png|jpg|raw|metallib|aot|S)$|/\._'; then bad=1; fi
# every relative link in the documents must exist
while IFS=: read -r f l; do [ -e "$OUT/$l" ] || { echo "dead link in $f: $l"; bad=1; }; done < <(
    cd "$OUT" && grep -oHE '\]\([^)#:]+\)' *.md | sed -E 's/\]\(//; s/\)$//')
[ $bad -eq 0 ] || { echo "error: not committed, see above"; exit 1; }
cd "$OUT"; git add -A
git diff --cached --quiet && { echo "nothing new"; exit 0; }
git -c user.name=IZZATscripts -c user.email=noreply@localhost commit -q -m "$MSG"
git log --oneline -1; git ls-files | wc -l
