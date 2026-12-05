#!/usr/bin/env bash
set -euo pipefail

# Wrapper for an unmodified upstream Z3-Noodler build.

resolve_solver() {
    local override=$1
    local script_dir repo_root package_build home_build candidate
    if [ -n "$override" ]; then
        if [ -x "$override" ]; then
            printf '%s\n' "$override"
            return 0
        fi
        echo "Error: requested Z3-Noodler binary is not executable: '$override'" >&2
        return 1
    fi
    if [ -n "${Z3_NOODLER_BIN:-}" ]; then
        if [ -x "$Z3_NOODLER_BIN" ]; then
            printf '%s\n' "$Z3_NOODLER_BIN"
            return 0
        fi
        echo "Error: Z3_NOODLER_BIN is not executable: '$Z3_NOODLER_BIN'" >&2
        return 1
    fi

    script_dir="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
    repo_root="$(cd -- "$script_dir/../.." && pwd)"
    package_build="$repo_root/solvers/z3-noodler/build/z3"
    if [ -x "$package_build" ]; then
        printf '%s\n' "$package_build"
        return 0
    fi

    home_build=""
    if [ -n "${HOME:-}" ]; then
        home_build="$HOME/z3-noodler/build/z3"
        if [ -x "$home_build" ]; then
            printf '%s\n' "$home_build"
            return 0
        fi
    fi
    candidate="$(command -v z3-noodler 2>/dev/null || true)"
    if [ -n "$candidate" ] && [ -x "$candidate" ]; then
        printf '%s\n' "$candidate"
        return 0
    fi
    echo "Error: upstream Z3-Noodler not found; use solvers/z3-noodler/build/z3, set Z3_NOODLER_BIN, or add z3-noodler to PATH" >&2
    return 1
}

resolve_timeout_command() {
    local os candidate command_name
    local -a candidates
    os="$(uname -s)"
    case "$os" in
        Darwin) candidates=(gtimeout timeout) ;;
        Linux) candidates=(timeout gtimeout) ;;
        *)
            echo "Error: unsupported OS '$os'" >&2
            return 1
            ;;
    esac
    for command_name in "${candidates[@]}"; do
        candidate="$(command -v "$command_name" 2>/dev/null || true)"
        if [ -n "$candidate" ] && [ -x "$candidate" ]; then
            printf '%s\n' "$candidate"
            return 0
        fi
    done
    echo "Error: GNU timeout not found; install coreutils" >&2
    return 1
}

BINARY_OVERRIDE=""
TIMEOUT_OPTION=""
PRINT_BINARY=0
POSITIONAL=()
while [ "$#" -gt 0 ]; do
    case "$1" in
        --binary)
            [ "$#" -ge 2 ] || { echo "Error: --binary requires a path" >&2; exit 2; }
            BINARY_OVERRIDE=$2
            shift 2
            ;;
        --timeout)
            [ "$#" -ge 2 ] || { echo "Error: --timeout requires seconds" >&2; exit 2; }
            TIMEOUT_OPTION=$2
            shift 2
            ;;
        --print-binary)
            PRINT_BINARY=1
            shift
            ;;
        --)
            shift
            while [ "$#" -gt 0 ]; do
                POSITIONAL+=("$1")
                shift
            done
            ;;
        -*)
            echo "Error: unsupported wrapper option '$1'" >&2
            exit 2
            ;;
        *)
            POSITIONAL+=("$1")
            shift
            ;;
    esac
done

SOLVER_PATH="$(resolve_solver "$BINARY_OVERRIDE")" || exit 1
if [ "$PRINT_BINARY" -eq 1 ]; then
    printf '%s\n' "$SOLVER_PATH"
    exit 0
fi

SOLVER_ARGS=()
if [ "${Z3_NOODLER_STATISTICS:-0}" = "1" ]; then
    SOLVER_ARGS+=(-st)
fi
SOLVER_ARGS+=(model=true smt.string_solver=noodler)
if [ "${Z3_NOODLER_MODEL_VALIDATE:-0}" = "1" ]; then
    SOLVER_ARGS+=(model_validate=true)
fi

if [ -n "$TIMEOUT_OPTION" ]; then
    if [ "${#POSITIONAL[@]}" -ne 1 ]; then
        echo "Usage: $0 [--binary PATH] --timeout SEC <smt_file>" >&2
        exit 2
    fi
    SMT_FILE=${POSITIONAL[0]}
    TIMEOUT=$TIMEOUT_OPTION
elif [ "${#POSITIONAL[@]}" -eq 1 ]; then
    SMT_FILE=${POSITIONAL[0]}
    TIMEOUT=0
elif [ "${#POSITIONAL[@]}" -eq 2 ]; then
    SMT_FILE=${POSITIONAL[0]}
    TIMEOUT=${POSITIONAL[1]}
else
    echo "Usage: $0 [--binary PATH] [--timeout SEC] <smt_file> [timeout]" >&2
    exit 2
fi

if ! [[ "$TIMEOUT" =~ ^[0-9]+([.][0-9]+)?$ ]]; then
    echo "Error: timeout must be a non-negative number of seconds" >&2
    exit 2
fi
if [ ! -f "$SMT_FILE" ]; then
    echo "Error: SMT file does not exist: '$SMT_FILE'" >&2
    exit 2
fi

cleanup() {
    pkill -P "$$" 2>/dev/null || true
    exit 1
}
trap cleanup SIGINT SIGTERM

if awk "BEGIN { exit !($TIMEOUT <= 0) }"; then
    "$SOLVER_PATH" "${SOLVER_ARGS[@]}" "$SMT_FILE"
else
    TIMEOUT_CMD="$(resolve_timeout_command)" || exit 1
    "$TIMEOUT_CMD" --kill-after=1 "$TIMEOUT" "$SOLVER_PATH" \
        "${SOLVER_ARGS[@]}" "$SMT_FILE"
fi
