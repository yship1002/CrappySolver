#!/bin/bash
# Submit the linear h_s ROOT NODE runs (run on a login node): 20 refit rounds, no branching.
#   ./start_hs.sh                          all three: ex844-20s, process-20s, process-40s
#   ./start_hs.sh ex844-20s                only the ones named
#   WALL=24:00:00 ./start_hs.sh            longer wall time (default 08:00:00)
#   ROUNDS=40 ./start_hs.sh                more root rounds (default 20)
# CODE = repository to build (default: the folder of this script), OUT = output folder.
set -eo pipefail
CODE=${CODE:-$(cd "$(dirname "$0")" && pwd)}
OUT=${OUT:-/storage/project/r-jscott319-0/jyang872/CrappySolver_srun/hs_linear_root}
WALL=${WALL:-08:00:00}
ROUNDS=${ROUNDS:-20}
export HS_ROOT_ONLY=1 HS_ROOT_ROUNDS=$ROUNDS   # passed to the job by --export=ALL
mkdir -p "$OUT"          # Slurm does not create the output folder

CASES=("$@")
[ ${#CASES[@]} -eq 0 ] && CASES=(ex844-20s process-20s process-40s)

for NAME in "${CASES[@]}"; do
    case $NAME in   # UBD: centralized Gurobi (test <model> <S> solve); TOL: 1% of |UBD|
        ex844-20s)   MODEL=ex844;   NS=20; UBD=748.333;  TOL=7.48 ;;
        process-20s) MODEL=process; NS=20; UBD=-4422.39; TOL=44.2 ;;
        process-40s) MODEL=process; NS=40; UBD=-7264.69; TOL=72.6 ;;
        *) echo "unknown case $NAME" >&2; exit 1 ;;
    esac
    sbatch -J "hs-root-$NAME" -t "$WALL" --output="$OUT/%x_%j.out" \
        --export=ALL,MODEL=$MODEL,NS=$NS,UBD=$UBD,TOL=$TOL,CODE="$CODE",OUT="$OUT",NAME=$NAME \
        "$CODE/hs.sbatch"
done
