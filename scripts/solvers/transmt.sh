#!/usr/bin/env bash
set -euo pipefail

# Wrapper for the TranSMT research prototype.

resolve_solver() {
    local override=$1
    local script_dir repo_root current_build candidate
    if [ -n "$override" ]; then
        if [ -x "$override" ]; then
            printf '%s\n' "$override"
            return 0
        fi
        echo "Error: requested TranSMT binary is not executable: '$override'" >&2
        return 1
    fi
    if [ -n "${TRANSMT_BIN:-}" ]; then
        if [ -x "$TRANSMT_BIN" ]; then
            printf '%s\n' "$TRANSMT_BIN"
            return 0
        fi
        echo "Error: TRANSMT_BIN is not executable: '$TRANSMT_BIN'" >&2
        return 1
    fi

    script_dir="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
    repo_root="$(cd -- "$script_dir/../.." && pwd)"
    current_build="$repo_root/transmt/build/z3"
    if [ -x "$current_build" ]; then
        printf '%s\n' "$current_build"
        return 0
    fi
    candidate="$(command -v transmt 2>/dev/null || true)"
    if [ -n "$candidate" ] && [ -x "$candidate" ]; then
        printf '%s\n' "$candidate"
        return 0
    fi
    echo "Error: TranSMT not found; set TRANSMT_BIN or build it with CMake" >&2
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

PROFILE="${TRANSMT_PROFILE:-full}"
BINARY_OVERRIDE=""
TIMEOUT_OPTION=""
PRINT_BINARY=0
PRINT_PROFILE=0
POSITIONAL=()
while [ "$#" -gt 0 ]; do
    case "$1" in
        --profile)
            [ "$#" -ge 2 ] || { echo "Error: --profile requires a value" >&2; exit 2; }
            PROFILE=$2
            shift 2
            ;;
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
        --print-profile)
            PRINT_PROFILE=1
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

TRANSMT_PARIKH=true
TRANSMT_FACTOR=true
TRANSMT_WITNESS=true
TRANSMT_PATH=true
TRANSMT_LOCAL=true
case "$PROFILE" in
    full)
        ;;
    no-pcp)
        TRANSMT_PARIKH=false
        TRANSMT_FACTOR=false
        ;;
    no-parikh)
        TRANSMT_PARIKH=false
        ;;
    no-factor)
        TRANSMT_FACTOR=false
        ;;
    no-witness)
        TRANSMT_WITNESS=false
        ;;
    no-path)
        TRANSMT_PATH=false
        ;;
    no-local)
        TRANSMT_LOCAL=false
        ;;
    *)
        echo "Error: unsupported TranSMT profile '$PROFILE'" >&2
        exit 2
        ;;
esac

if [ "$PRINT_PROFILE" -eq 1 ]; then
    printf 'profile\tparikh\tfactor\twitness\tpath\tlocal\n'
    printf '%s\t%s\t%s\t%s\t%s\t%s\n' \
        "$PROFILE" "$TRANSMT_PARIKH" "$TRANSMT_FACTOR" \
        "$TRANSMT_WITNESS" "$TRANSMT_PATH" "$TRANSMT_LOCAL"
    exit 0
fi

SOLVER_PATH="$(resolve_solver "$BINARY_OVERRIDE")" || exit 1
if [ "$PRINT_BINARY" -eq 1 ]; then
    printf '%s\n' "$SOLVER_PATH"
    exit 0
fi

SOLVER_ARGS=()
if [ "${TRANSMT_STATISTICS:-0}" = "1" ]; then
    SOLVER_ARGS+=(-st)
fi
if [ "${TRANSMT_TRACE:-0}" = "1" ]; then
    SOLVER_ARGS+=(-tr:transmt)
fi
SOLVER_ARGS+=(
    model=true
    smt.string_solver=noodler
    smt.str.transmt=true
    "smt.str.transmt.parikh=$TRANSMT_PARIKH"
    "smt.str.transmt.factor=$TRANSMT_FACTOR"
    "smt.str.transmt.witness=$TRANSMT_WITNESS"
    "smt.str.transmt.path=$TRANSMT_PATH"
    "smt.str.transmt.local=$TRANSMT_LOCAL"
)
if [ "${TRANSMT_MODEL_VALIDATE:-0}" = "1" ]; then
    SOLVER_ARGS+=(model_validate=true)
fi

if [ -n "$TIMEOUT_OPTION" ]; then
    if [ "${#POSITIONAL[@]}" -ne 1 ]; then
        echo "Usage: $0 [--profile PROFILE] [--binary PATH] --timeout SEC <smt_file>" >&2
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
    echo "Usage: $0 [--profile PROFILE] [--binary PATH] [--timeout SEC] <smt_file> [timeout]" >&2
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
