#!/usr/bin/env bash
# Assembles the project site: the landing page, the simulator, the brand images and the devlog.
#
#   tools/site/build.sh [output folder]      default: build/site
#
#   SITE_URL=https://host/path   makes the address of the link-preview image absolute.
#
# The site is plain files: open build/site/index.html, or serve the folder with any web server.
# The script refuses to finish if a page would ask another host for anything.
set -euo pipefail

here="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
root="$(cd "$here/../.." && pwd)"
out="${1:-$root/build/site}"
marker=".pocket-brain-site"

# Only ever empty a folder this script made.
if [[ -e "$out" && -n "$(ls -A "$out" 2>/dev/null)" && ! -e "$out/$marker" ]]; then
  echo "site: $out is not empty and was not made by this script; choose another folder." >&2
  exit 1
fi
rm -rf "${out:?}"
mkdir -p "$out/sim" "$out/brand" "$out/devlog"
touch "$out/$marker" "$out/.nojekyll"

cp "$root/site/index.html" "$out/index.html"
# The simulator on the site shows the neutral demo habits (docs/brand.md).
sed 's/<html lang="en" data-lang="en">/<html lang="en" data-lang="en" data-demo>/' \
  "$root/tools/pbmock/index.html" > "$out/sim/index.html"
grep -q '<html lang="en" data-lang="en" data-demo>' "$out/sim/index.html" || {
  echo "site: could not mark the simulator page as the demo." >&2; exit 1; }
cp -R "$root/tools/pbmock/fonts" "$out/sim/fonts"
cp -R "$root/docs/brand/." "$out/brand/"
cp -R "$root/devlog/." "$out/devlog/"

# The devlog pages were written to be read from the repository. On the site:
#  - their screen images come from the demo set (docs/brand/screens), like every other page;
#  - their links to documents of the repository go to the repository.
repo="${REPO_URL:-https://github.com/sonixz/pocket-brain}"
for page in "$out"/devlog/*.html; do
  sed -i -E \
    -e 's#(src=")\.\./docs/img/pocket-habit-rc5/#\1../brand/screens/#g' \
    -e 's#(src=")\.\./docs/brand/#\1../brand/#g' \
    -e "s#(href=\")\\.\\./([^\"]+\\.(md|json))#\\1${repo%/}/blob/main/\\2#g" \
    "$page"
done

if [[ -n "${SITE_URL:-}" ]]; then
  sed -i "s#content=\"brand/social-preview.png\"#content=\"${SITE_URL%/}/brand/social-preview.png\"#" "$out/index.html"
fi

# A page may link to another site, but must not load anything from one.
if grep -R -n -E "(src|srcset|action|data|poster)=[\"']?(https?:)?//|url\([\"']?(https?:)?//|@import|<link[^>]+href=[\"']?(https?:)?//" \
     --include='*.html' --include='*.css' --include='*.svg' "$out"; then
  echo "site: a page loads something from another host (lines above)." >&2
  exit 1
fi

# Every file a page points to inside the site must be in the site.
python3 -I - "$out" <<'PY'
import pathlib, re, sys
out = pathlib.Path(sys.argv[1]).resolve()
missing = []
for page in sorted(out.rglob("*.html")):
    text = page.read_text(encoding="utf-8")
    for ref in re.findall(r'(?:src|href)="([^"]+)"', text):
        if re.match(r"[a-z][a-z0-9+.-]*:|#|//", ref):
            continue
        target = (page.parent / ref.split("#")[0].split("?")[0]).resolve()
        if out not in target.parents and target != out or not target.exists():
            missing.append(f"{page.relative_to(out)}: {ref}")
if missing:
    print("site: a page points to a file that is not in the site:", *missing, sep="\n  ", file=sys.stderr)
    sys.exit(1)
PY

echo "site: $(find "$out" -type f | wc -l) files in $out"
