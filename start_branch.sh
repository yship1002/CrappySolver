#!/bin/bash
# Submit linear h_s FULL branch-and-bound runs (run on a login node): 20 refit rounds at the root, then branching.
# Every case is submitted twice, as two jobs:
#   refit    every child node solves with its parent's weights and refits once for its own children
#   norefit  no fitting below the root: every node keeps the best root weights (HS_NO_CHILD_REFIT)
#   ./start_branch.sh                        process-20s, process-40s, edunits_nocp-3s (6 jobs)
#   ./start_branch.sh ex844-20s              only the ones named
#   VERSIONS=norefit ./start_branch.sh       only one of the two versions
#   ROUNDS=40 ./start_branch.sh              more root rounds (default 20)
#   WALL=24:00:00 ./start_branch.sh          longer wall time (default 08:00:00)
# CODE = repository to build (default: the folder of this script), OUT = output folder.
set -eo pipefail
CODE=${CODE:-$(cd "$(dirname "$0")" && pwd)}
OUT=${OUT:-/storage/project/r-jscott319-0/jyang872/CrappySolver_srun/nofit_comparison}
WALL=${WALL:-08:00:00}
ROUNDS=${ROUNDS:-20}
VERSIONS=${VERSIONS:-"refit norefit"}

unset HS_ROOT_ONLY HS_ROOT_SECONDS HS_ROOT_FILE HS_COMPARE_THETA   # leftovers in the shell would change the run
export HS_ROOT_ROUNDS=$ROUNDS                                     # passed to the job by --export=ALL
mkdir -p "$OUT"          # Slurm does not create the output folder

CASES=("$@")
[ ${#CASES[@]} -eq 0 ] && CASES=(process-20s process-40s edunits_nocp-3s)

for NAME in "${CASES[@]}"; do
    case $NAME in   # TOL: 1% of |UBD|
        ex844-20s)       MODEL=ex844;        NS=20; UBD=748.333;  TOL=7.48 ;;
        process-20s)     MODEL=process;      NS=20; UBD=-4422.39; TOL=44.2 ;;
        process-40s)     MODEL=process;      NS=40; UBD=-7264.69; TOL=72.6 ;;
        edunits_nocp-3s) MODEL=edunits_nocp; NS=3;  UBD=85139.2;  TOL=851.4 ;;
        *) echo "unknown case $NAME" >&2; exit 1 ;;
    esac
    for VERSION in $VERSIONS; do
        case $VERSION in   # the program only checks whether HS_NO_CHILD_REFIT is set
            refit)   unset HS_NO_CHILD_REFIT ;;
            norefit) export HS_NO_CHILD_REFIT=1 ;;
            *) echo "unknown version $VERSION" >&2; exit 1 ;;
        esac
        sbatch -J "hs-bb-$NAME-$VERSION" -t "$WALL" --output="$OUT/%x_%j.out" \
            --export=ALL,MODEL=$MODEL,NS=$NS,UBD=$UBD,TOL=$TOL,CODE="$CODE",OUT="$OUT",NAME=$NAME-$VERSION \
            "$CODE/hs.sbatch"
    done
done
