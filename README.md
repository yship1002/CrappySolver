# CrappySolver
Naive Global MINLP solver by Jingzhi Yang

## h_s (branch hs-noMPI)

Scenario s solves `min cost_s + d_s(y)` with `d_s = mean_t h_t - h_s` (sums to zero over scenarios), see `src/HsFit.h`.
The root runs 10 rounds (solve all scenarios, refit the weights by a CPLEX LP); every other node solves once and refits once for its children.

Local: `build/<exe> <ex844|process|ex722> <scenarios> <UBD> <tolerance> [records.json]`, or `... <scenarios> solve` for the reference UBD.
Cluster: `./start_hs.sh` (see the header of that script).
