#!/usr/bin/env bash
set -euo pipefail

target=${1:-vendor/picaGL}
commit=39039f3a40d4e5bc6c69aac96668401d121c002b
url=https://github.com/masterfeizz/picaGL.git

if [[ -e "$target" ]]; then
    if [[ ! -d "$target/.git" || "$(git -C "$target" rev-parse HEAD)" != "$commit" ]]; then
        printf '%s\n' "picaGL already exists at $target. Use an empty directory or commit $commit." >&2
        exit 1
    fi
else
    mkdir -p "$(dirname "$target")"
    staging=$(mktemp -d "$target.tmp.XXXXXX")
    trap 'rm -rf "$staging"' EXIT
    git -C "$staging" init -q
    git -C "$staging" fetch --depth=1 "$url" "$commit"
    git -C "$staging" checkout --quiet --detach FETCH_HEAD
    mv "$staging" "$target"
fi

# Current libctru uses __3DS__ in place of the legacy platform defines.
sed -i 's/-DARM11 -D_3DS/-D__3DS__/; s/-Wall -Werror/-Wall/' "$target/Makefile"
