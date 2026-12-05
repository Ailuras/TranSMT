#!/usr/bin/env bash
set -euo pipefail

solver_root="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
dry_run=0
if [ "${1:-}" = "--dry-run" ]; then
    dry_run=1
    shift
fi
if [ "$#" -ne 0 ]; then
    echo "Usage: $0 [--dry-run]" >&2
    exit 2
fi

fetch_revision() {
    local name=$1 repository=$2 revision=$3
    local destination="$solver_root/$name"
    local staging_root staging current expected origin

    if [ -e "$destination" ]; then
        current="$(git -C "$destination" rev-parse HEAD 2>/dev/null || true)"
        expected="$(git -C "$destination" rev-parse "${revision}^{commit}" 2>/dev/null || true)"
        origin="$(git -C "$destination" config --get remote.origin.url 2>/dev/null || true)"
        if [ -n "$current" ] && [ "$current" = "$expected" ] &&
           [ "$origin" = "$repository" ]; then
            printf '[reuse] %s %s\n' "$name" "$current"
            return 0
        fi
        echo "Error: refusing to overwrite '$destination'" >&2
        return 1
    fi

    echo "[fetch] $name"
    if [ "$dry_run" -eq 1 ]; then
        printf 'git clone --filter=blob:none %s %s\n' \
            "$repository" "$destination"
        printf 'git -C %s checkout --detach %s\n' \
            "$destination" "$revision"
        return 0
    fi

    staging_root="$(mktemp -d "$solver_root/.fetch-${name}.XXXXXX")"
    staging="$staging_root/repository"
    if ! git clone --filter=blob:none "$repository" "$staging"; then
        echo "Error: clone failed; diagnostic files remain in '$staging_root'" >&2
        return 1
    fi
    if ! git -C "$staging" checkout --detach "$revision"; then
        echo "Error: checkout failed; diagnostic files remain in '$staging_root'" >&2
        return 1
    fi
    mv "$staging" "$destination"
    rmdir "$staging_root"
    printf '[revision] %s %s\n' "$name" "$(git -C "$destination" rev-parse HEAD)"
}

fetch_revision z3 \
    https://github.com/Z3Prover/z3.git \
    c9a4a5907
fetch_revision cvc5 \
    https://github.com/cvc5/cvc5.git \
    ed5e08073b
fetch_revision ostrich \
    https://github.com/uuverifiers/ostrich.git \
    v2.0.1
fetch_revision z3-noodler \
    https://github.com/VeriFIT/z3-noodler.git \
    859a0eddc70954a2

echo "[fetch] all baseline sources are ready under $solver_root"
