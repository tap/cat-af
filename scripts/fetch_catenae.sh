#!/usr/bin/env bash
# Copyright 2026 Timothy Place
#
# Fetches the catenae cat-af builds against, at the commit catenae.pin names, into ../catenae
# beside this checkout or into DIR. cat-af holds no copy of catenae and no submodule: its build
# finds the checkout there, or where CAT_AF_CATENAE_ROOT names it, and stops when the checkout is
# not at the pin (cmake/cat_af_catenae.cmake).
#
#   scripts/fetch_catenae.sh [DIR] [COMMIT]
#
# COMMIT, a commit or a branch of catenae's, is fetched in place of the pin's, as the nightly
# fetches main; the build is then configured with -DCAT_AF_CHECK_PIN=OFF. An existing checkout is
# fetched into and moved, its own work left alone only if it has none: one with changes is refused.
# Prints the checkout's path and commit on its last line.
set -euo pipefail

here="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
dest="${1:-$here/../catenae}"
want="${2:-$(tr -d '[:space:]' <"$here/catenae.pin")}"
url="${CAT_AF_CATENAE_URL:-https://github.com/tap/catenae}"

if [ ! -d "$dest/.git" ]; then
    mkdir -p "$dest"
    git init -q "$dest"
    git -C "$dest" remote add origin "$url"
fi
if [ -n "$(git -C "$dest" status --porcelain --untracked-files=no)" ]; then
    echo "::error::$dest has changes of its own; fetch into another directory" >&2
    exit 1
fi
git -C "$dest" fetch -q --depth 1 origin "$want"
git -C "$dest" checkout -q --detach FETCH_HEAD

actual="$(git -C "$dest" rev-parse HEAD)"
if [ -z "${2:-}" ] && [ "$actual" != "$want" ]; then
    echo "::error::catenae is at $actual, not the pinned $want" >&2
    exit 1
fi
echo "$(cd "$dest" && pwd) $actual"
