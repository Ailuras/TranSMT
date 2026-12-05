#!/usr/bin/env bash

resolve_solver() {
    local script_dir repo_root package_build preferred candidate
    if [ -n "${OSTRICH_BIN:-}" ]; then
        if [ -x "$OSTRICH_BIN" ]; then
            echo "$OSTRICH_BIN"
            return 0
        fi
        echo "Error: OSTRICH_BIN is not executable: '$OSTRICH_BIN'" >&2
        return 1
    fi
    script_dir="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
    repo_root="$(cd -- "$script_dir/../.." && pwd)"
    package_build="$repo_root/solvers/ostrich/ostrich"
    if [ -x "$package_build" ]; then
        echo "$package_build"
        return 0
    fi
    preferred="${HOME:-}/ostrich/ostrich"
    if [ -x "$preferred" ]; then
        echo "$preferred"
        return 0
    fi
    candidate="$(command -v ostrich 2>/dev/null || true)"
    if [ -n "$candidate" ] && [ -x "$candidate" ]; then
        echo "$candidate"
        return 0
    fi
    echo "Error: OSTRICH not found; use solvers/ostrich/ostrich, set OSTRICH_BIN, or add ostrich to PATH" >&2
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

acquire_linux_cpu() {
    local taskset_path flock_path allowed token first last cpu lock_dir lock_fd
    local -a ranges cpus=()

    taskset_path="$(command -v taskset 2>/dev/null || true)"
    flock_path="$(command -v flock 2>/dev/null || true)"
    if [ -z "$taskset_path" ] || [ -z "$flock_path" ]; then
        echo "Error: OSTRICH requires taskset and flock on Linux" >&2
        return 1
    fi

    allowed="$(awk '$1 == "Cpus_allowed_list:" { print $2; exit }' /proc/self/status)"
    IFS=',' read -r -a ranges <<< "$allowed"
    for token in "${ranges[@]}"; do
        if [[ "$token" =~ ^([0-9]+)-([0-9]+)$ ]]; then
            first=$((10#${BASH_REMATCH[1]}))
            last=$((10#${BASH_REMATCH[2]}))
        elif [[ "$token" =~ ^[0-9]+$ ]]; then
            first=$((10#$token))
            last=$first
        else
            echo "Error: Cannot read the allowed CPU list" >&2
            return 1
        fi
        for ((cpu=first; cpu<=last; cpu++)); do
            cpus+=("$cpu")
        done
    done
    if [ "${#cpus[@]}" -eq 0 ]; then
        echo "Error: No CPU is available to OSTRICH" >&2
        return 1
    fi

    umask 077
    lock_dir="/tmp/transmt-ostrich-${UID:-$(id -u)}"
    mkdir -p "$lock_dir" && chmod 700 "$lock_dir" || return 1
    while :; do
        for cpu in "${cpus[@]}"; do
            exec {lock_fd}>"$lock_dir/cpu-$cpu.lock" || return 1
            "$flock_path" -n "$lock_fd"
            case "$?" in
                0)
                    CPU_LOCK_FD="$lock_fd"
                    CPU_ID="$cpu"
                    TASKSET_BIN="$taskset_path"
                    return 0
                    ;;
                1) exec {lock_fd}>&- ;;
                *)
                    exec {lock_fd}>&-
                    echo "Error: Cannot lock a CPU for OSTRICH" >&2
                    return 1
                    ;;
            esac
        done
        sleep 0.1
    done
}

SOLVER_PATH="$(resolve_solver)" || exit 1
if [ "$#" -eq 1 ] && [ "$1" = "--print-binary" ]; then
    printf '%s\n' "$SOLVER_PATH"
    exit 0
fi

run_ostrich() {
    "$@" 2>&1 | grep -v -E "Loading|OSTRICH|Matthew|For more|contributions|Running|Considered|Warning|^\s*$|^\s*\.\.\." | grep -E "sat|unsat|unknown|model|define-fun|\(|\)|^$"
    local -a pipeline_status=("${PIPESTATUS[@]}")
    if [ "${pipeline_status[0]}" -ne 0 ]; then
        return "${pipeline_status[0]}"
    fi
    return "${pipeline_status[2]}"
}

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

# The benchmark corpus uses one check-sat per file. Keep Ostrich in its default
# non-incremental mode; the incremental flag triggers errors on valid inputs.
RUN_PREFIX=()
if [ "$(uname -s)" != Linux ]; then
    echo "Error: OSTRICH single-core execution is only supported on Linux" >&2
    exit 1
fi
acquire_linux_cpu || exit 1
RUN_PREFIX=("$TASKSET_BIN" --cpu-list "$CPU_ID")
SOLVER_ARGS=(-quiet -logo -runtime -portfolio=none -threads=1 "$SMT_FILE")
if [ "${OSTRICH_MODEL:-0}" = "1" ]; then
    SOLVER_ARGS=(+model "${SOLVER_ARGS[@]}")
fi

# Run ostrich — with or without timeout.
if awk "BEGIN { exit !($TIMEOUT <= 0) }"; then
    run_ostrich "${RUN_PREFIX[@]}" "$SOLVER_PATH" "${SOLVER_ARGS[@]}"
else
    TIMEOUT_CMD="$(resolve_timeout_command)" || exit 1
    run_ostrich "${RUN_PREFIX[@]}" "$TIMEOUT_CMD" --kill-after=1 "$TIMEOUT" "$SOLVER_PATH" "${SOLVER_ARGS[@]}"
fi
