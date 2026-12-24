#!/bin/bash
# Submit the EDUnits benchmark (run on a login node): EDUnits_nocp (the rcf6 model, 6 first-stage variables, 3 scenarios),
# linear h_s, ROOT NODE only, 20 refit rounds. Model case, UBD and tolerance are defined in start_hs.sh.
#   ./start_edunits.sh
#   ROUNDS=40 ./start_edunits.sh           more root rounds (default 20)
#   WALL=24:00:00 ./start_edunits.sh       longer wall time (default 08:00:00)
set -eo pipefail
HERE=$(cd "$(dirname "$0")" && pwd)
# an old checkout of the model library would silently run the old 16-variable model
grep -q "scenario_model (hs=False)" "$HERE/Crappy_Fuzzy_Problem_Library/EDUnits_nocp.cpp" \
    || { echo "Crappy_Fuzzy_Problem_Library/EDUnits_nocp.cpp is not the rcf6 version (git submodule update?)" >&2; exit 1; }
export OUT=${OUT:-/storage/project/r-jscott319-0/jyang872/CrappySolver_srun/edunits_nocp_linear_root}
exec "$HERE/start_hs.sh" edunits_nocp-3s
