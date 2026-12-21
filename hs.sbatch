#!/bin/bash
#SBATCH -Jhs
#SBATCH --account=gts-jscott319
#SBATCH -N1 --ntasks-per-node=1
#SBATCH --mem-per-cpu=16G
#SBATCH -t08:00:00
#SBATCH -qinferno
#SBATCH --signal=TERM@60
#SBATCH --mail-type=BEGIN,END,FAIL
#SBATCH --mail-user=jyang872@gatech.edu
# One h_s run. Submit through start_hs.sh, which sets MODEL, NS, UBD, TOL, CODE, OUT and NAME.
set -eo pipefail
: "${MODEL:?submit with start_hs.sh}" "${NS:?}" "${UBD:?}" "${TOL:?}" "${CODE:?}" "${OUT:?}" "${NAME:?}"

export OMPI_MCA_mpi_abort_print_stack=1
module load openmpi/4.1.5
module load metis/5.1.0
module load openblas/0.3.23
module load boost/1.86.0-atomic
module load cplex/22.1
module load gurobi/13.0.1

# one build folder per job, so that jobs started together do not overwrite each other
BUILD=$OUT/build/${NAME}_${SLURM_JOB_ID}
cmake --fresh -S "$CODE" -B "$BUILD" \
  -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_CXX_COMPILER=mpic++ \
  -DCPLEX_ROOT_DIR="/usr/local/pace-apps/manual/packages/cplex/22.1" \
  -DGUROBI_ROOT_DIR="/usr/local/pace-apps/manual/packages/gurobi/13.0.1" \
  -DIPOPT_ROOT_DIR="/storage/project/r-jscott319-0/shared/ipopt" \
  -DIS_ARM64_OSX=OFF \
  -DEXECUTABLE_NAME=hs
cmake --build "$BUILD"

# the records .json is written only when the run finishes; the .out file has every round and iteration
srun --unbuffered "$BUILD/hs" "$MODEL" "$NS" "$UBD" "$TOL" "$OUT/${NAME}_${SLURM_JOB_ID}.json"
