#!/bin/bash
# Submit the EDUnits benchmark (run on a login node): EDUnits_nocp (the rcf6 model, 6 first-stage variables, 3 scenarios),
# linear h_s, ROOT NODE only, 20 refit rounds.
#   ./start_edunits.sh
#   ROUNDS=40 ./start_edunits.sh           more root rounds (default 20)
#   WALL=24:00:00 ./start_edunits.sh       longer wall time (default 08:00:00)
# CODE = repository to build (default: the folder of this script), OUT = output folder.
set -eo pipefail
CODE=${CODE:-$(cd "$(dirname "$0")" && pwd)}
OUT=${OUT:-/storage/project/r-jscott319-0/jyang872/CrappySolver_srun/edunits_nocp_linear_root}
WALL=${WALL:-08:00:00}
ROUNDS=${ROUNDS:-20}

NAME=edunits_nocp-3s
MODEL=edunits_nocp
NS=3
UBD=85139.2      # best known point of EDUnits_nocp_rcf6.py
TOL=851.4        # 1% of UBD

# an old checkout of the model library would silently run the old 16-variable model
grep -q "scenario_model (hs=False)" "$CODE/Crappy_Fuzzy_Problem_Library/EDUnits_nocp.cpp" \
    || { echo "Crappy_Fuzzy_Problem_Library/EDUnits_nocp.cpp is not the rcf6 version (git submodule update?)" >&2; exit 1; }

export HS_ROOT_ONLY=1 HS_ROOT_ROUNDS=$ROUNDS   # passed to the job by --export=ALL
mkdir -p "$OUT"          # Slurm does not create the output folder
sbatch -J "hs-root-$NAME" -t "$WALL" --output="$OUT/%x_%j.out" \
    --export=ALL,MODEL=$MODEL,NS=$NS,UBD=$UBD,TOL=$TOL,CODE="$CODE",OUT="$OUT",NAME=$NAME \
    "$CODE/hs.sbatch"
