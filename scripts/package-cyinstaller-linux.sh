#!/usr/bin/env bash
set -euo pipefail

if [[ $# -lt 4 || $# -gt 5 || $(uname -s) != Linux || $(uname -m) != x86_64 ]]; then
    echo "Usage (Linux x86-64): $0 BUILD CYINSTALL CYINSTALLER_SOURCE OUTPUT [PREVIOUS_UPDATE_JSON]" >&2
    exit 2
fi
project=$(cd -- "$(dirname -- "$0")/.." && pwd -P)
build=$(realpath -e -- "$1")
engine=$(realpath -e -- "$2")
engine_source=$(realpath -e -- "$3")
output=$(realpath -m -- "$4")
if [[ -d "$output" && -n "$(find "$output" -mindepth 1 -maxdepth 1 -print -quit)" ]]; then
    echo "Use an empty release output directory: $output" >&2
    exit 2
fi
if [[ ! -x "$engine" || ! -x "$(dirname -- "$engine")/cyinstall-ui" ]]; then
    echo "Use the matching Linux cyinstall and cyinstall-ui binaries in one folder." >&2
    exit 2
fi
version=$(sed -nE 's/^project\(CyVideoLab VERSION ([0-9]+\.[0-9]+\.[0-9]+) .*/\1/p' "$project/CMakeLists.txt")
if [[ -z "$version" ]] || ! grep -Fqx "CMAKE_PROJECT_VERSION:STATIC=$version" "$build/CMakeCache.txt"; then
    echo "Configure and build CyVideoLab for the current release version." >&2
    exit 2
fi

stage=$(mktemp -d)
trap 'rm -rf -- "$stage"' EXIT
stage=$(realpath -e -- "$stage")
if ! command -v patchelf >/dev/null; then
    echo "Install patchelf to make bundled Linux libraries relocatable." >&2
    exit 2
fi
mkdir -p "$stage/assets"
cp -- "$project/LICENSE" "$stage/assets/LICENSE.txt"
python3 - "$project/.cyinstaller/cyinstaller.json.in" "$stage/cyinstaller.json" <<'PY'
import json
from pathlib import Path
import sys

source, target = map(Path, sys.argv[1:])
manifest = json.loads(source.read_text(encoding="utf-8"))
if manifest.get("signing") != {"mode": "github"}:
    raise SystemExit("This distribution requires explicit signing.mode: github.")
if (manifest['app']['name'] != 'CyVideoLab' or
        manifest['install'].get('default_dir') != '{programs}/{app.name}' or
        manifest['install'].get('allow_custom_dir') is not True):
    raise SystemExit('Keep the CyVideoLab product name, its user Programs parent and a selectable installation directory.')
platform = manifest["platforms"]["linux"]
manifest["platforms"] = {"linux": platform}
manifest["portable"].pop("windows", None)
manifest["integration"]["shortcuts"] = [item for item in manifest["integration"]["shortcuts"]
    if item.get("when", {}).get("option") != "platform" or item["when"].get("equals") == "linux"]
manifest.pop("prerequisites", None)
target.write_text(json.dumps(manifest, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
PY
"$engine" manifest validate "$stage/cyinstaller.json"
cmake --install "$build" --config Release --component Desktop --prefix "$stage/payload"
# Keep each runtime library name when CyInstaller resolves paths in the archive.
while IFS= read -r -d '' link; do
    target=$(realpath -e -- "$link")
    if [[ "$target" != "$stage/payload/"* || ! -f "$target" ]]; then
        printf 'Unsupported payload symlink: %s\n' "$link" >&2
        exit 2
    fi
    ln -fT -- "$target" "$link"
done < <(find "$stage/payload" -type l -print0)
app="$stage/payload/bin/cyvideolab_desktop"
while IFS= read -r -d '' library; do
    patchelf --set-rpath '$ORIGIN' "$library"
done < <(find "$stage/payload/lib" -type f -name '*.so*' -print0)
patchelf --set-rpath '$ORIGIN/../lib' "$app"
if [[ ! -x "$app" ]] || ! runtime=$(env -u LD_LIBRARY_PATH ldd "$app") || grep -q 'not found' <<<"$runtime"; then
    printf '%s\n' "${runtime:-Missing desktop executable}" >&2
    exit 2
fi
python3 - "$stage/payload" "$runtime" <<'PY'
from pathlib import Path
import re
import sys

payload = Path(sys.argv[1]).resolve()
for name in re.findall(r'=> (/\S+)', sys.argv[2]):
    library = Path(name).resolve()
    if not library.is_relative_to(payload) and not any(library.is_relative_to(Path(base)) for base in ['/usr/lib', '/lib', '/lib64']):
        raise SystemExit(f'Unbundled non-system library: {library}')
PY
mkdir -p "$stage/payload/LICENCES/CyInstaller"
cp -- "$engine_source/LICENSE" "$stage/payload/LICENCES/CyInstaller-MIT.txt"
if [[ -d "$engine_source/licenses" ]]; then
    cp -a -- "$engine_source/licenses/." "$stage/payload/LICENCES/CyInstaller/"
fi
args=(release --manifest "$stage/cyinstaller.json" --changelog "$project/CHANGELOG.md"
    --app-dir "$stage/payload" --version "$version" --platform linux-x64 --out "$stage/release" --no-websetup)
if [[ $# -eq 5 ]]; then
    args+=(--previous "$(realpath -e -- "$5")")
fi
"$engine" "${args[@]}"
# dpkg-deb needs Unix directory permissions. Build on Linux's filesystem, then
# copy complete artifacts to the requested output (which may be a WSL Windows mount).
mkdir -p "$output"
cp -a -- "$stage/release/." "$output/"
