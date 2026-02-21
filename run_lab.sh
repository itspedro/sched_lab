#!/usr/bin/env bash


# Depende dos binários compilados: ./bin/spin e ./bin/bench
# Compile antes com: make
#
# Cenários executados:
#   A) nice 0  vs nice +10 vs nice +19   (ambos os SOs — mesma interface)
#   B) macOS: normal vs taskpolicy background
#   C) Linux:  SCHED_OTHER (CFS) vs SCHED_RR  (requer --rt)
#
# Uso:
#   ./run_lab.sh [--runs N] [--seconds T] [--core N] [--rt] [--json] [--logdir DIR]

set -euo pipefail

RUNS=3
SECONDS_RUN=10
CORE=0
ENABLE_RT=0
JSON_FLAG=""
LOGDIR="bench_logs"

while [[ $# -gt 0 ]]; do
    case "$1" in
        --runs)    RUNS="$2";         shift 2 ;;
        --seconds) SECONDS_RUN="$2";  shift 2 ;;
        --core)    CORE="$2";         shift 2 ;;
        --rt)      ENABLE_RT=1;       shift ;;
        --json)    JSON_FLAG="--json"; shift ;;
        --logdir)  LOGDIR="$2";       shift 2 ;;
        -h|--help)
            echo "Uso: $0 [--runs N] [--seconds T] [--core N] [--rt] [--json] [--logdir DIR]"
            exit 0 ;;
        *) echo "Argumento desconhecido: $1" >&2; exit 1 ;;
    esac
done

OS="$(uname -s)"

# Verificações
[[ -x ./bin/spin  ]] || { echo "Erro: ./bin/spin não encontrado. Execute 'make' primeiro." >&2; exit 1; }
[[ -x ./bin/bench ]] || { echo "Erro: ./bin/bench não encontrado. Execute 'make' primeiro." >&2; exit 1; }
mkdir -p "$LOGDIR"

hr() { printf "\n\033[1m%s\033[0m\n" "────────────────────────────────────────────────────────────────"; }

pinned() {
    if [[ "$OS" == "Linux" ]] && command -v taskset >/dev/null 2>&1; then
        taskset -c "$CORE" "$@"
    else
        "$@"
    fi
}

run_bench() {
    pinned ./bin/bench --runs "$RUNS" --seconds "$SECONDS_RUN" --logdir "$LOGDIR" $JSON_FLAG "$@"
}

hr
echo "sched_lab  |  OS: $OS  |  runs: $RUNS  |  seconds: $SECONDS_RUN"
[[ "$OS" == "Linux" ]] && echo "Core (Linux pinned): $CORE"
echo "Logs em: $LOGDIR"

hr
echo "CENÁRIO A — Impacto de nice/setpriority (ambos os SOs)"
echo
echo "Nota: no macOS, o efeito de nice pode ser limitado pelo QoS do XNU."
echo
echo

run_bench --label "normal  (nice  0)"
run_bench --label "low     (nice +10)" --nice 10
run_bench --label "lowest  (nice +19)" --nice 19

if [[ "$OS" == "Darwin" ]]; then
    hr
    echo "CENÁRIO B — macOS: QoS background (taskpolicy)"
    echo
    echo "taskpolicy -c background ativa o tier de QoS mais baixo no XNU."
    echo
    echo

    # Roda bench com taskpolicy envolvendo o processo inteiro.
    # bench faz fork; filho herda a policy antes do exec de spin.
    taskpolicy -c background \
        ./bin/bench --label "macOS background (QoS)" \
                --runs "$RUNS" --seconds "$SECONDS_RUN" --logdir "$LOGDIR" $JSON_FLAG
fi

if [[ "$OS" == "Linux" ]]; then
    hr
    echo "CENÁRIO B — Linux: CFS vs SCHED_RR (requer --rt e sudo)"
    echo

    if [[ "$ENABLE_RT" -eq 0 ]]; then
        echo "  (Pulado — execute com --rt para habilitar)"
    else
        echo "  Executando CFS baseline (preso ao core $CORE)..."
        run_bench --label "Linux CFS (SCHED_OTHER)"

        echo "  Executando SCHED_RR prio 20 (preso ao core $CORE)..."
        # chrt -r 20 aplica SCHED_RR; bench herda a política, spin herda via fork
        sudo taskset -c "$CORE" chrt -r 20 \
            ./bin/bench --label "Linux SCHED_RR (prio 20)" \
                    --runs "$RUNS" --seconds "$SECONDS_RUN" --logdir "$LOGDIR" $JSON_FLAG
    fi
fi

hr
echo "Concluído."
