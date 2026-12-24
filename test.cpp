#include "src/Algo.h"
#include "src/BBNode.h"
#include <fstream>
#include <string>
#include <sstream>
// The model is chosen at run time (see the usage message in main).
#include <Crappy_Fuzzy_Problem_Library/Ex722.h>
#include <Crappy_Fuzzy_Problem_Library/EDUnits.h>
#include <Crappy_Fuzzy_Problem_Library/EDUnits_nocp.h>
#include <Crappy_Fuzzy_Problem_Library/ProcessModel.h>
#include <Crappy_Fuzzy_Problem_Library/Ex844.h>
#include <cereal/types/vector.hpp>
#include <cereal/types/utility.hpp>   // <-- THIS is the important one
#include <cereal/types/string.hpp>
#include <cereal/types/map.hpp>
#include <cereal/archives/binary.hpp>
#include <cereal/archives/json.hpp>
int insideAlgo::lbd_calculation_count=0;
double insideAlgo::lbd_calculation_time=0;
bool insideAlgo::in_strong_branching=false;
int insideAlgo::sb_lbd_calculation_count=0;
double insideAlgo::sb_lbd_calculation_time=0;
int insideAlgo::ubd_calculation_count=0;
double insideAlgo::ubd_calculation_time=0;
int BBHeuristic::refresh_meter=0;
int BBNode::node_counter=0;
double outsideAlgo::refit_time=0;
int outsideAlgo::refit_count=0;

// ============================ USER CONFIG (edit only this block) ============================
constexpr UBDSolver UBD_SOLVER    = UBDSolver::GUROBI;
constexpr bool      UBD_ROOT_ONLY = true;     // true: inner UBD solve at the root only (UBD_EVERY_K_NODES ignored); false: also every k-th child node
constexpr int       UBD_EVERY_K_NODES = 10;   // inner Ipopt/Gurobi UBD solve at the root and every k-th child node (1 = every node)
// =============================================================================================

int main(int argc, char* argv[]) {
    // current cap BB inside to 2000 iterations
    //ProcessMode: -1060.14(10s) -4422.39(20s, UBD -4422.39) (40s: UBD -7264.69)
    //Ex844:2014.79(10s) (20s: UBD 748.34, see run)
    //CrudeModel: -18502.5(3s)
    //Ex722:   new diverse 5-scenario version: UBD -92551.4 (solver-verified); 20s: UBD -37283.5
    // CHPSIze:3.03*1000
    //Edunits:58240 (58216.75904279342+13.16696553855068+10.649036512259626)
    //edunits_nocp:56844

    // usage: test <ex844|process|ex722|edunits|edunits_nocp> <scenarios> <provided UBD> <absolute tolerance> [records.json]
    //        test <ex844|process|ex722|edunits|edunits_nocp> <scenarios> solve        (centralized Gurobi solve, prints the reference UBD)
    if (argc<4 || (std::string(argv[3])!="solve" && argc<5)){
        std::cerr<<"usage: "<<argv[0]<<" <ex844|process|ex722|edunits|edunits_nocp> <scenarios> <UBD> <tolerance> [records.json]\n"
                 <<"       "<<argv[0]<<" <ex844|process|ex722|edunits|edunits_nocp> <scenarios> solve"<<std::endl;
        return 1;
    }
    const std::string name=argv[1];
    const int num_scenarios=std::stoi(argv[2]);
    Ipopt::SmartPtr<STModel> model;
    if (name=="ex844") model=new Ex844Model(BranchingStrategy::pseudo,num_scenarios);
    else if (name=="process") model=new ProcessModel(BranchingStrategy::pseudo,num_scenarios);
    else if (name=="ex722") model=new Ex722Model(BranchingStrategy::pseudo,num_scenarios);
    else if (name=="edunits") model=new EDUnits(BranchingStrategy::pseudo); // 3 units = 3 scenarios
    else if (name=="edunits_nocp") model=new EDUnits_nocp(BranchingStrategy::pseudo);
    else { std::cerr<<"unknown model "<<name<<std::endl; return 1; }
    if (static_cast<int>(model->scenario_names.size())!=num_scenarios){
        std::cerr<<name<<" has no "<<num_scenarios<<"-scenario version"<<std::endl; return 1;
    }
    if (std::string(argv[3])=="solve"){
        insideAlgo central(GetRawPtr(model),ScenarioNames::SCENARIO1,INFINITY,true,UBDSolver::GUROBI);
        std::cout<<"UBD is: "<<central.calculateUBD(&(central.rootNode()),1)<<std::endl;
        std::cout<<"First stage solution:";
        for (size_t i=0;i<central.rootNode().first_stage_IX.size() && i<central.rootNode().UBD_solution.size();i++) std::cout<<" "<<central.rootNode().UBD_solution[i];
        std::cout<<std::endl;
        return 0;
    }
    const double PROVIDED_UBD=std::stod(argv[3]);
    const double TOLERANCE=std::stod(argv[4]);
    std::cout << "Model config: " << name << ", scenarios=" << num_scenarios << ", UBD=" << PROVIDED_UBD << ", tol=" << TOLERANCE << std::endl;
    // for (auto scenario_name : model.scenario_names) {
    //     insideAlgo CZalgo(&model,scenario_name,INFINITY,false,UBDSolver::GUROBI); // provide UBD for outer layer
    //     std::cout<<"("<<CZalgo.model->perturb_coeffs[scenario_name][0]<<", "<<CZalgo.model->perturb_coeffs[scenario_name][1]<<", "<<-CZalgo.calculateLBD(&(CZalgo.activeNodes[0]), 1,false)<<")"<<std::endl;
        
    // }
    //outsideAlgo CZalgo(&model,-4422.39,UBDSolver::GUROBI); // ProcessModel 20s UBD (original)
    outsideAlgo CZalgo(GetRawPtr(model),PROVIDED_UBD,UBD_SOLVER);
    CZalgo.bestUBDforInfinity=true;
    CZalgo.ubd_every_k_nodes=UBD_EVERY_K_NODES;
    CZalgo.ubd_root_only=UBD_ROOT_ONLY;
    CZalgo.override_inside_strategy=true;                       // inner solver branching heuristic (outer layer keeps the model's strategy)
    CZalgo.inside_strategy=BranchingStrategy::pseudo;        // relwidth: no inner strong branching, branch on largest relative width; pseudo: reliability/pseudocost
    CZalgo.sb_node_limit=0;     // inner trees: strong branching only at the root (insideAlgo::solve); no probing at any branching afterwards
    CZalgo.compare_theta=std::getenv("HS_COMPARE_THETA")!=nullptr;
    if (const char* file=std::getenv("HS_ROOT_FILE")) CZalgo.root_file=file;
    if (const char* text=std::getenv("HS_ROOT_ROUNDS")) CZalgo.root_rounds=std::stoi(text);
    if (const char* text=std::getenv("HS_ROOT_SECONDS")) CZalgo.root_seconds=std::stod(text);
    if (CZalgo.root_seconds>0) std::cout<<"Root: run rounds until "<<CZalgo.root_seconds<<" s"<<std::endl;
    CZalgo.fix_child_theta=std::getenv("HS_NO_CHILD_REFIT")!=nullptr;
    std::cout<<"h_s: linear, child refit "<<(CZalgo.fix_child_theta?"off":"on")<<std::endl;
    CZalgo.root_only=std::getenv("HS_ROOT_ONLY")!=nullptr;
    if (CZalgo.root_only) std::cout<<"Root node only: "<<CZalgo.root_rounds<<" rounds"<<std::endl;
    CZalgo.solve(TOLERANCE);

    if (argc>5){
        std::ofstream os(argv[5]);
        cereal::JSONOutputArchive oarchive(os);
        oarchive(cereal::make_nvp("outsideAlgo", CZalgo));
    }
    return 0;
}


// have to be use unit if given a first stage interval to verify
// have to be used unit with CZ with OBBT worth try template let's reuse it.
// have to use currentdensity = 0
// weirdSB on a particular pt from feasible solution 
// weight recent info vs distant info strong branching

// weird strong branching
//LBD:1e-4,1e-4
//OBBT:1e-4,1e-4
// outside use relwidth please delete
// 0.01-0.03 interesting
// strong branching on a very small interval to see improvemen LP solution find optimal
// objective <  cut to the problem
// break chain
// more empahiss on cpaex
// FBBT later since OBBT is more comprehensive 
// make sure current has reasonal number from tarun
// Kannan's paper on 2018
