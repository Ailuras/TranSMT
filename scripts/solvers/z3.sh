#!/usr/bin/env bash

resolve_solver() {
    local script_dir repo_root package_build preferred candidate
    if [ -n "${Z3_BIN:-}" ]; then
        if [ -x "$Z3_BIN" ]; then
            echo "$Z3_BIN"
            return 0
        fi
        echo "Error: Z3_BIN is not executable: '$Z3_BIN'" >&2
        return 1
    fi
    script_dir="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
    repo_root="$(cd -- "$script_dir/../.." && pwd)"
    package_build="$repo_root/solvers/z3/build/z3"
    if [ -x "$package_build" ]; then
        echo "$package_build"
        return 0
    fi
    preferred="${HOME:-}/z3/build/z3"
    if [ -x "$preferred" ]; then
        echo "$preferred"
        return 0
    fi
    candidate="$(command -v z3 2>/dev/null || true)"
    if [ -n "$candidate" ] && [ -x "$candidate" ]; then
        echo "$candidate"
        return 0
    fi
    echo "Error: Z3 not found; use solvers/z3/build/z3, set Z3_BIN, or add z3 to PATH" >&2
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
            echo "Error: Unsupported OS '$os'" >&2
            return 1
            ;;
    esac
    for command_name in "${candidates[@]}"; do
        candidate="$(command -v "$command_name" 2>/dev/null || true)"
        if [ -n "$candidate" ] && [ -x "$candidate" ]; then
            echo "$candidate"
            return 0
        fi
    done
    echo "Error: GNU timeout not found; install coreutils (brew install coreutils on macOS)" >&2
    return 1
}

SOLVER_PATH="$(resolve_solver)" || exit 1
if [ "$#" -eq 1 ] && [ "$1" = "--print-binary" ]; then
    printf '%s\n' "$SOLVER_PATH"
    exit 0
fi

# Function to kill all child processes
cleanup() {
    pkill -P "$$"
    exit 1
}

# Set up trap for Ctrl+C
trap cleanup SIGINT SIGTERM

# Accept: <smt_file> [timeout]
if [ $# -eq 1 ]; then
    SMT_FILE=$1
    TIMEOUT=0
elif [ $# -eq 2 ]; then
    SMT_FILE=$1
    TIMEOUT=$2
else
    echo "Usage: $0 <smt_file> [timeout]"
    echo "Example: $0 problem.smt2 300"
    echo "Example: $0 problem.smt2"
    exit 1
fi

# Check if timeout is a non-negative number in seconds (0 = unlimited)
if ! [[ "$TIMEOUT" =~ ^[0-9]+([.][0-9]+)?$ ]]; then
    echo "Error: Timeout must be a non-negative number in seconds (0 = unlimited)"
    exit 1
fi

# Check if SMT file exists
if [ ! -f "$SMT_FILE" ]; then
    echo "Error: SMT file '$SMT_FILE' does not exist"
    exit 1
fi

# Run z3 — with or without timeout
if awk "BEGIN { exit !($TIMEOUT <= 0) }"; then
    "$SOLVER_PATH" model=true "$SMT_FILE"
else
    TIMEOUT_CMD="$(resolve_timeout_command)" || exit 1
    "$TIMEOUT_CMD" --kill-after=1 "$TIMEOUT" "$SOLVER_PATH" model=true "$SMT_FILE"
fi
