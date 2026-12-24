#ifndef Algo_TPP
#define Algo_TPP

template<typename T>
Algo<T>::Algo(STModel* model) {
    this->model = model;
    this->iterations=0;
}
template<typename T>
typename Algo<T>::NodeIt Algo<T>::getWorstNodeIt() {
    return this->activeNodes.begin(); // smallest LBD; ties resolved by insertion order
}
template<typename T>
double Algo<T>::getBestUBD() {
    double bestUBD = std::numeric_limits<double>::infinity();
    for (const auto& kv : this->activeNodes) {
        if (kv.second.UBD < bestUBD) {
            bestUBD = kv.second.UBD;
        }
    }
    return bestUBD;
}

template<typename T>
double Algo<T>::getWorstLBD() {
    if (this->activeNodes.empty()) return std::numeric_limits<double>::infinity();
    return this->activeNodes.begin()->first;
}

template<typename T>
void Algo<T>::fathomNodes(double UBD) {
    // drop every node with LBD >= UBD: they sit at the tail of the ordered map
    this->activeNodes.erase(this->activeNodes.lower_bound(UBD), this->activeNodes.end());
}

outsideAlgo::outsideAlgo(STModel* model,double provided_UBD,UBDSolver solver) : Algo<BBNode>(model) {
    this->ubd_solver = solver;
    this->bestUBD = provided_UBD;
    this->insertNode(BBNode(model->first_stage_IX,model->second_stage_IX,model->branching_strategy));
    const int S=static_cast<int>(model->scenario_names.size());
    this->hsfit=HsFit(model->first_stage_IX,S,std::max(std::abs(provided_UBD),1.0)/S); // sigma = |UBD|/S
    this->rootNode().theta=this->hsfit.zero();
    this->rootNode().theta_accepted=this->hsfit.zero();
    this->root_box=model->first_stage_IX;
}
double outsideAlgo::cheatstrongbranching(BBNode* node,double tolerance){
    double new_LBD=0.0;
    for (auto& scenario_name : this->model->scenario_names){
        this->model->scenario_name=scenario_name;
        this->model->first_stage_IX=node->first_stage_IX;
        this->model->second_stage_IX=node->second_stage_IX;
        insideAlgo temp_inside_algo(this->model,scenario_name,INFINITY,false,this->ubd_solver);
        const int w=static_cast<int>(scenario_name);
        temp_inside_algo.hs_term=this->hsfit.term(node->theta,w);
        new_LBD+=temp_inside_algo.calculateUBD(&(temp_inside_algo.rootNode()),tolerance);
        if (temp_inside_algo.incumbentUBD<INFINITY){
            this->hsfit.addPoint(temp_inside_algo.hs_term,w,temp_inside_algo.incumbent_x,temp_inside_algo.incumbentUBD);
        }
    }
    return new_LBD;
}
void outsideAlgo::strongbranching(BBNode* node,double tolerance){
    double original_LBD=this->worstLBD;
    double original_UBD=this->bestUBD;
    int iterator=0;
    while (iterator < node->first_stage_IX.size()) { // use while loop to allow restrongbranching when infeasibility detected
        std::cout<<"Strong branching on first stage variable index: "<<iterator<<std::endl;
        BBNode child1 = *node;
        BBNode child2 = *node;
        double branch_point = (node->first_stage_IX[iterator].l() + node->first_stage_IX[iterator].u()) / 2.0;
        double range=branch_point - node->first_stage_IX[iterator].l();
        child1.first_stage_IX[iterator] = mc::Interval(child1.first_stage_IX[iterator].l(), branch_point);
        child2.first_stage_IX[iterator] = mc::Interval(branch_point, child2.first_stage_IX[iterator].u());

        double left_LBD=this->cheatstrongbranching(&child1,tolerance); // this is cheating version
        double right_LBD=this->cheatstrongbranching(&child2,tolerance); 
        //double left_LBD=this->calculateLBD(&child1,tolerance); // this is real world version
        //double right_LBD=this->calculateLBD(&child2,tolerance);

        if (left_LBD == INFINITY){
            // left child is infeasible, right child no improve split one more time
            if (right_LBD==INFINITY){
                // both child are infeasible, this is an infeasible problem
                node->LBD=INFINITY;
                return;
            }

            node->first_stage_IX[iterator] = mc::Interval(branch_point,node->first_stage_IX[iterator].u());
            continue; // rebranch on the same variable again further split
            
        }else if (right_LBD == INFINITY){

            // reduce range
            node->first_stage_IX[iterator] = mc::Interval(node->first_stage_IX[iterator].l(),branch_point);
            continue;
        }else{
            // both child are feasible
            node->branchheuristic.updateWeights(iterator, left_LBD-original_LBD, right_LBD-original_LBD,range,USE_inside_weights::NO);
        }

        iterator++;
    }
}
int outsideAlgo::branchNodeAtIdx(NodeIt it,double tolerance) {
    BBNode& cur=it->second;
    double original_LBD= cur.LBD;
    BBNode child1 = cur; // Copy current node
    BBNode::node_counter++; // Increment node index for child nodes
    child1.node_id = BBNode::node_counter; // Assign unique ID to child1
    BBNode child2 = cur; // Copy current node
    BBNode::node_counter++; // Increment node index for child nodes
    child2.node_id = BBNode::node_counter; // Assign unique ID to child2
    int branch_idx=0;
    double range=0.0;
    branch_idx = cur.branchheuristic.getBranchingVarIndex(cur.first_stage_IX);
    std::cout<<"Branching on first stage variable index: "<<branch_idx<<std::endl;
    double branch_point = cur.branchheuristic.getBranchingPoint(branch_idx,cur.first_stage_IX,cur.second_stage_IX);
    range=branch_point-cur.first_stage_IX[branch_idx].l();
    child1.first_stage_IX[branch_idx] = mc::Interval(cur.first_stage_IX[branch_idx].l(), branch_point);
    child2.first_stage_IX[branch_idx] = mc::Interval(branch_point, cur.first_stage_IX[branch_idx].u());

    // processing left child
    int initial_lbd_calculation_count=insideAlgo::lbd_calculation_count;
    double initial_lbd_calculation_time=insideAlgo::lbd_calculation_time;


    this->calculateLBD(&child1, tolerance);
    this->LBD_calculation_time_records.push_back(insideAlgo::lbd_calculation_time-initial_lbd_calculation_time); // record LBD calculation time for child1
    this->LBD_calculation_records.push_back(insideAlgo::lbd_calculation_count-initial_lbd_calculation_count); // record LBD calculation count for child1
    std::vector<std::pair<double, double>> initial_first_stage_IX_record; // record the first stage IX for child1
    for (const auto& interval : child1.first_stage_IX) {
        initial_first_stage_IX_record.push_back({interval.l(), interval.u()});
    }
    this->first_stage_IX_record.push_back(initial_first_stage_IX_record);
    this->LBD_values_records.push_back(child1.LBD); // record LBD value for child1

    // processing right child
    initial_lbd_calculation_count=insideAlgo::lbd_calculation_count;
    initial_lbd_calculation_time=insideAlgo::lbd_calculation_time;


    //this->printFirstStageIX(&child2); // print first stage IX for child2 before calculating LBD


    this->calculateLBD(&child2, tolerance);
    this->LBD_calculation_time_records.push_back(insideAlgo::lbd_calculation_time-initial_lbd_calculation_time); // record LBD calculation time for child2
    this->LBD_calculation_records.push_back(insideAlgo::lbd_calculation_count-initial_lbd_calculation_count);
    initial_first_stage_IX_record.clear();
    for (const auto& interval : child2.first_stage_IX) {
        initial_first_stage_IX_record.push_back({interval.l(), interval.u()});
    }
    this->first_stage_IX_record.push_back(initial_first_stage_IX_record);
    this->LBD_values_records.push_back(child2.LBD);


    if (child1.LBD == INFINITY){
        // left child is infeasible, right child infeasible
        if (child2.LBD == INFINITY){
            // no need to update heuristic if both child are infeasible
        }else{
            // left child is infeasible, right child improve
            if (this->bestUBDforInfinity){
                child1.branchheuristic.updateWeights(branch_idx,
                            this->bestUBD-original_LBD, (child2.LBD - original_LBD),range,USE_inside_weights::NO); // set to bestUBD of this subproblem to avoid infitinity pseducost update
                child2.branchheuristic.updateWeights(branch_idx,
                            this->bestUBD-original_LBD, (child2.LBD - original_LBD),range,USE_inside_weights::NO); // set to bestUBD of this subproblem to avoid infitinity pseducost update
            }else{
                child1.branchheuristic.updateWeights(branch_idx,
                    0, (child2.LBD - original_LBD),range,USE_inside_weights::NO); // set to bestUBD of this subproblem to avoid infitinity pseducost update
                child2.branchheuristic.updateWeights(branch_idx,
                    0, (child2.LBD - original_LBD),range,USE_inside_weights::NO); // set to bestUBD of this subproblem to avoid infitinity pseducost update
        
            }
        }
    }else if (child2.LBD == INFINITY){
        // right child is infeasible, left child improve
        if (this->bestUBDforInfinity){
            child1.branchheuristic.updateWeights(branch_idx,
            (child1.LBD - original_LBD), this->bestUBD-original_LBD,range,USE_inside_weights::NO); // set to bestUBD of this subproblem to avoid infitinity pseducost update
            child2.branchheuristic.updateWeights(branch_idx,
            (child1.LBD - original_LBD), this->bestUBD-original_LBD,range,USE_inside_weights::NO); // set to bestUBD of this subproblem to avoid infitinity pseducost update
        }else{

            child1.branchheuristic.updateWeights(branch_idx,
                (child1.LBD - original_LBD), 0,range,USE_inside_weights::NO); // set to bestUBD of this subproblem to avoid infitinity pseducost update
            child2.branchheuristic.updateWeights(branch_idx,
                (child1.LBD - original_LBD), 0,range,USE_inside_weights::NO); // set to bestUBD of this subproblem to avoid infitinity pseducost update
        }
    }else{
        // both child are feasible
        child1.branchheuristic.updateWeights(branch_idx,
            (child1.LBD - original_LBD), (child2.LBD - original_LBD),range,USE_inside_weights::NO);
        child2.branchheuristic.updateWeights(branch_idx,
            (child1.LBD - original_LBD), (child2.LBD - original_LBD),range,USE_inside_weights::NO);
    }

    this->activeNodes.erase(it); // cur dangles from here on
    this->insertNode(std::move(child1));
    this->insertNode(std::move(child2));
    return branch_idx;
}
double outsideAlgo::calculateUBD(BBNode* node,double tolerance) {
    node->UBD = this->bestUBD;
    return node->UBD;
}
double outsideAlgo::solveScenarios(BBNode* node,const HsFit::Theta& theta,double tolerance){
    // this is the inner layer
    double totalLBD = 0.0;
    node->scenario_LBDs.assign(this->model->scenario_names.size(),0.0);

    for (auto scenario_name : this->model->scenario_names) {

        this->model->scenario_name = scenario_name;
        this->model->first_stage_IX = node->first_stage_IX;
        this->model->second_stage_IX = node->second_stage_IX;
        const int w=static_cast<int>(scenario_name);
        insideAlgo inneralgo(this->model,scenario_name,INFINITY,false,this->ubd_solver);
        inneralgo.hs_term=this->hsfit.term(theta,w);
        inneralgo.ubd_every_k_nodes=this->ubd_every_k_nodes; // pass the UBD frequency to inner algo
        inneralgo.ubd_root_only=this->ubd_root_only;
        inneralgo.sb_node_limit=this->sb_node_limit;
        if (this->override_inside_strategy) inneralgo.setInsideStrategy(this->inside_strategy);
        inneralgo.bestUBDforInfinity=this->bestUBDforInfinity; // pass the setting for bestUBDforInfinity to inner algo
        double scenario_LBD=inneralgo.solve(tolerance/(2*this->model->scenario_names.size())); // set inner tolerance to be eps/2s
        node->scenario_LBDs[w]=scenario_LBD;

        std::cout<<"Scenario "<<w<<" LBD: "<<scenario_LBD<<std::endl;
        if (scenario_LBD == INFINITY) {
            // if any scenario is infeasible, then the node is infeasible
            return INFINITY;
        }
        totalLBD += scenario_LBD;
        if (this->add_pool_points && inneralgo.incumbentUBD<INFINITY){
            this->hsfit.addPoint(inneralgo.hs_term,w,inneralgo.incumbent_x,inneralgo.incumbentUBD);
        }
    }
    return totalLBD;
}
bool outsideAlgo::refitTheta(const HsFit::Theta& centre,double delta,BBNode* node,HsFit::Theta& result){
    double predicted=0.0, seconds=0.0;
    const bool ok=this->hsfit.refit(centre,delta,node->first_stage_IX,result,predicted,seconds);
    outsideAlgo::refit_time+=seconds;
    insideAlgo::lbd_calculation_time+=seconds; // the refit LP counts as LBD time
    if (ok){
        outsideAlgo::refit_count++;
        std::cout<<"HsFit: LP predicted "<<predicted<<" (not a bound), "<<seconds<<" s, pool "<<this->hsfit.poolSize()<<" points"<<std::endl;
    }
    return ok;
}
std::string outsideAlgo::rootKey(double tolerance) const{
    std::ostringstream key;
    key.precision(17);
    key<<"linear scenarios "<<this->model->scenario_names.size()<<" UBD "<<this->bestUBD<<" tol "<<tolerance<<" rounds "<<this->root_rounds<<" box";
    for (const auto& x : this->root_box) key<<" "<<x.l()<<" "<<x.u();
    return key.str();
}
void outsideAlgo::saveRoot(const BBNode& node,double tolerance) const{
    std::ofstream out(this->root_file);
    out.precision(17);
    out<<this->rootKey(tolerance)<<"\n"<<node.LBD<<"\n"<<node.theta.w.size();
    for (double v : node.theta.w) out<<" "<<v;
    out<<"\n"<<node.scenario_LBDs.size();
    for (double v : node.scenario_LBDs) out<<" "<<v;
    out<<"\n";
    this->hsfit.savePool(out);
    std::cout<<"Root checkpoint written to "<<this->root_file<<std::endl;
}
bool outsideAlgo::loadRoot(BBNode* node,double tolerance){
    std::ifstream in(this->root_file);
    if (!in) return false;
    std::string key;
    std::getline(in,key);
    if (key!=this->rootKey(tolerance)) throw std::runtime_error("root checkpoint "+this->root_file+" belongs to another problem or setting");
    size_t count=0;
    in>>node->LBD>>count;
    node->theta.w.assign(count,0.0);
    for (double& v : node->theta.w) in>>v;
    in>>count;
    node->scenario_LBDs.assign(count,0.0);
    for (double& v : node->scenario_LBDs) in>>v;
    if (!this->hsfit.loadPool(in)) throw std::runtime_error("root checkpoint "+this->root_file+" is incomplete");
    node->theta_accepted=node->theta;
    node->theta_tested=node->theta;
    std::cout<<"Root read from "<<this->root_file<<": LBD "<<node->LBD<<", pool "<<this->hsfit.poolSize()<<" points"<<std::endl;
    return true;
}
void outsideAlgo::calculateRootLBD(BBNode* node,double tolerance){
    if (!this->root_file.empty()){
        if (this->loadRoot(node,tolerance)) return;
    }
    HsFit::Theta theta=node->theta, best_theta=node->theta;
    double best=-INFINITY, delta=1.0;
    const auto root_start=std::chrono::steady_clock::now();
    for (int r=1;this->root_seconds>0 || r<=this->root_rounds;r++){
        const double total=this->solveScenarios(node,theta,tolerance);
        const double elapsed=std::chrono::duration<double>(std::chrono::steady_clock::now()-root_start).count();
        const bool last= this->root_seconds>0 ? elapsed>=this->root_seconds : r==this->root_rounds;
        const bool improved=total>best;
        if (improved){
            best=total;
            best_theta=theta;
        }
        if (r>1) delta=improved ? std::min(2*delta,8.0) : std::max(delta/2,0.05); // trust region
        std::cout<<"Root round "<<r<<": total "<<total<<", best "<<best<<", delta "<<delta<<", elapsed "<<elapsed<<" s"<<std::endl;
        if (total==INFINITY || last) break;
        HsFit::Theta next;
        if (!this->refitTheta(best_theta,delta,node,next)) break;
        theta=next;
    }
    node->LBD=best;
    node->theta=best_theta;
    node->theta_accepted=best_theta;
    node->theta_tested=best_theta;
    if (!this->root_file.empty()) this->saveRoot(*node,tolerance);
}
double outsideAlgo::calculateLBD(BBNode* node,double tolerance,bool verbose) {
    // child node: one solve with the parent's theta, then one refit for its own children
    const double parent_LBD=node->LBD;
    const HsFit::Theta solved=node->theta; // the parent's theta
    double with_parent_theta=0.0;
    if (this->compare_theta){
        BBNode copy=*node; // same box; nothing of this solve reaches the search
        this->add_pool_points=false;
        with_parent_theta=this->solveScenarios(&copy,node->theta_tested,tolerance);
        this->add_pool_points=true;
    }
    const double total=this->solveScenarios(node,solved,tolerance);
    if (total==INFINITY){
        node->LBD=INFINITY;
        return INFINITY;
    }
    node->LBD=std::max(total,parent_LBD);
    if (this->compare_theta) std::cout<<"Compare: parent bound "<<parent_LBD<<" | A (parent theta) "<<with_parent_theta<<" | B (refit theta) "<<total<<std::endl;
    node->theta_tested=solved;
    std::cout<<"Node total "<<total<<", parent bound "<<parent_LBD<<", node bound "<<node->LBD<<std::endl;
    const HsFit::Theta centre= total>=parent_LBD ? solved : node->theta_accepted;
    node->theta_accepted=centre;
    if (this->fix_child_theta) node->theta=solved;
    else {
        HsFit::Theta next;
        this->refitTheta(centre,1.0,node,next); // next == centre if no refit was possible
        node->theta=next;
    }
    return node->LBD;
}
void outsideAlgo::printFirstStageIX(BBNode* node){
    std::cout<<"First stage IX for node "<<node->node_id<<": ";
    for (const auto& interval : node->first_stage_IX) {
        std::cout<<"["<<interval.l()<<","<<interval.u()<<"] "<<std::endl;
    }
    std::cout<<std::endl;
}
double outsideAlgo::solve(double tolerance) {

    auto start = std::chrono::high_resolution_clock::now();
    int initial_lbd_calculation_count=insideAlgo::lbd_calculation_count;
    double initial_lbd_calculation_time=insideAlgo::lbd_calculation_time;
    std::cout<<"Calculating LBD for root node..."<<std::endl;
    this->calculateRootLBD(&(this->rootNode()), tolerance);
    this->worstLBD=this->rootNode().LBD;
    this->rekeyRoot(); // key must follow the freshly computed root LBD
    std::cout<<"Finished calculating LBD for root node."<<std::endl;
    this->LBD_calculation_records.push_back(insideAlgo::lbd_calculation_count-initial_lbd_calculation_count); // record number of LBD calculation for root node
    std::vector<std::pair<double, double>> initial_first_stage_IX_record;  // record first stage variable bound
    for (const auto& interval : this->rootNode().first_stage_IX) {
        initial_first_stage_IX_record.push_back({interval.l(), interval.u()});
    }
    this->first_stage_IX_record.push_back(initial_first_stage_IX_record);
    this->LBD_values_records.push_back(this->rootNode().LBD); // record LBD value for root node
    this->LBD_calculation_time_records.push_back(insideAlgo::lbd_calculation_time-initial_lbd_calculation_time); // record LBD calculation time for root node
    if (this->root_only){
        const std::chrono::duration<double> wall=std::chrono::high_resolution_clock::now()-start;
        std::cout<<"Root only: UBD "<<this->bestUBD<<", LBD "<<this->worstLBD<<", Gap "<<this->bestUBD-this->worstLBD<<", Total Wall Time: "<<wall.count()<<" seconds"<<std::endl;
        std::cout<<"LBD time "<<insideAlgo::lbd_calculation_time<<" (count "<<insideAlgo::lbd_calculation_count<<"), LBD SB time "<<insideAlgo::sb_lbd_calculation_time
                 <<" (count "<<insideAlgo::sb_lbd_calculation_count<<"), UBD time "<<insideAlgo::ubd_calculation_time<<" (count "<<insideAlgo::ubd_calculation_count
                 <<"), refit LP time "<<outsideAlgo::refit_time<<" ("<<outsideAlgo::refit_count<<" refits)"<<std::endl;
        return this->worstLBD;
    }

    if (this->rootNode().branchheuristic.strategy==BranchingStrategy::pseudo){
        insideAlgo::StrongBranchingScope sb_scope; // LBD solves in here go to the sb_* counters
        std::cout<<"========================================"<<std::endl;
        std::cout<<"Started Outside Strong Branching"<<std::endl;
        std::cout<<"========================================"<<std::endl;
        this->strongbranching(&(this->rootNode()), tolerance);
        this->rekeyRoot(); // strong branching may change the root LBD
        std::cout<<"========================================"<<std::endl;
        std::cout<<"Finished Outside Strong Branching"<<std::endl;
        std::cout<<"========================================"<<std::endl;
    }
    double gap = (this->bestUBD - this->worstLBD); // abs gap calculation
    this->iterations = 0;

    // previous-iteration values of the global counters, used to print per-iteration deltas
    int prev_lbd_count=insideAlgo::lbd_calculation_count;
    double prev_lbd_time=insideAlgo::lbd_calculation_time;
    int prev_sb_lbd_count=insideAlgo::sb_lbd_calculation_count;
    double prev_sb_lbd_time=insideAlgo::sb_lbd_calculation_time;
    int prev_ubd_count=insideAlgo::ubd_calculation_count;
    double prev_ubd_time=insideAlgo::ubd_calculation_time;

    while (gap >= tolerance) {
        if (this->activeNodes.empty()) {
            break; // No more nodes to process
        }
        //get worst node idx
        auto idx=this->getWorstNodeIt();

        //branch node at idx
        int branch_var_idx= this->branchNodeAtIdx( idx,tolerance);


        //update UBD of nodeList and fathom by inf or value dominance
        this->fathomNodes(this->bestUBD);
        this->worstLBD=this->getWorstLBD();

        // update gap
        gap = (this->bestUBD - this->worstLBD); // absolute gap
        auto end = std::chrono::high_resolution_clock::now();
        std::chrono::duration<double> elapsed = end - start;

        std::cout<<"----------------------------------------"<<std::endl;
        std::cout<<"Iteration "<<this->iterations<<std::endl;
        std::cout<<"----------------------------------------"<<std::endl;
        std::cout<<"Current UBD: "<<this->bestUBD<<", LBD: "<<this->worstLBD<<", Gap: "<<gap<<" Total Wall Time: " << elapsed.count() << " seconds" << std::endl;
        std::cout<<"Total LBD time (excl. strong branching): "<<insideAlgo::lbd_calculation_time<<std::endl;
        std::cout<<"Total LBD calculations (excl. strong branching): "<<insideAlgo::lbd_calculation_count<<std::endl;
        std::cout<<"Total LBD time (strong branching): "<<insideAlgo::sb_lbd_calculation_time<<std::endl;
        std::cout<<"Total LBD calculations (strong branching): "<<insideAlgo::sb_lbd_calculation_count<<std::endl;
        std::cout<<"of which theta refit LP time: "<<outsideAlgo::refit_time<<", refits: "<<outsideAlgo::refit_count<<std::endl;
        std::cout<<"Total UBD time: "<<insideAlgo::ubd_calculation_time<<std::endl;
        std::cout<<"Total UBD calculations: "<<insideAlgo::ubd_calculation_count<<std::endl;
        std::cout<<"This iteration: LBD (excl. SB) time "<<insideAlgo::lbd_calculation_time-prev_lbd_time
                 <<" count "<<insideAlgo::lbd_calculation_count-prev_lbd_count
                 <<" | LBD (SB) time "<<insideAlgo::sb_lbd_calculation_time-prev_sb_lbd_time
                 <<" count "<<insideAlgo::sb_lbd_calculation_count-prev_sb_lbd_count
                 <<" | UBD time "<<insideAlgo::ubd_calculation_time-prev_ubd_time
                 <<" count "<<insideAlgo::ubd_calculation_count-prev_ubd_count<<std::endl;
        prev_lbd_count=insideAlgo::lbd_calculation_count;
        prev_lbd_time=insideAlgo::lbd_calculation_time;
        prev_sb_lbd_count=insideAlgo::sb_lbd_calculation_count;
        prev_sb_lbd_time=insideAlgo::sb_lbd_calculation_time;
        prev_ubd_count=insideAlgo::ubd_calculation_count;
        prev_ubd_time=insideAlgo::ubd_calculation_time;
        this->iterations++;
    }
    auto end = std::chrono::high_resolution_clock::now();
    std::chrono::duration<double> elapsed = end - start;
    std::cout<<"========================================"<<std::endl;
    std::cout<<"Algorithm terminated after "<<this->iterations<<" iterations."<<std::endl;
    std::cout<<"Total Wall Time: " << elapsed.count() << " seconds" << std::endl;
    std::cout<<"Best Solution: " << this->bestUBD << std::endl;

    return this->bestUBD;
}

insideAlgo::insideAlgo(STModel* model,ScenarioNames scenario_name,double provided_UBD,bool solvefullModel,UBDSolver solver) : Algo<xBBNode>(model) {
    this->scenario_name=scenario_name;
    this->provided_UBD=provided_UBD;
    this->solvefullModel=solvefullModel;
    this->ubd_solver = solver;
    if (this->solvefullModel){
        this->model->convertToCentralizedModel();
    }
    xBBNode root(this->model->first_stage_IX,this->model->second_stage_IX,
        this->model->branching_strategy,this->scenario_name);
    root.node_id=0;
    this->insertNode(std::move(root));


}
void insideAlgo::strongbranching(xBBNode* node,double tolerance){
    xBBNode node_copy=*node;
    //bool node_is_valid=this->validitycheck(&node_copy);
    node->strong_branching_storage.clear();
    node->strong_branching_storage.resize(node->first_stage_IX.size()+node->second_stage_IX.size());
    int first_stage_size=node->first_stage_IX.size();
    int second_stage_size=node->second_stage_IX.size();
    double original_LBD=node->LBD;
    double original_UBD=node->UBD;
    int iterator=0;
    std::vector<std::pair<double,double>> temp_weights;
    // continue SB until no variable has infinity weight
    while (iterator < first_stage_size+second_stage_size) {

        if (iterator<first_stage_size) { // first stage 
            double range_current=(node->first_stage_IX[iterator].u() - node->first_stage_IX[iterator].l());
            double range_initial=(node->branchheuristic.initial_first_stage_IX[iterator].u()-node->branchheuristic.initial_first_stage_IX[iterator].l());
            if (range_initial<1e-5 || range_current/range_initial < 1e-5){
                // if the initial range is too small, then skip strong branching on that variable
                temp_weights.push_back(std::pair(0,0));
                iterator++;
                continue;
            }


            xBBNode child1 = *node;
            xBBNode child2 = *node;
            double branch_point = (node->first_stage_IX[iterator].l() + node->first_stage_IX[iterator].u()) / 2.0;
            double range=branch_point - node->first_stage_IX[iterator].l();
            child1.first_stage_IX[iterator] = mc::Interval(child1.first_stage_IX[iterator].l(), branch_point);
            child2.first_stage_IX[iterator] = mc::Interval(branch_point, child2.first_stage_IX[iterator].u());
            
            double left_LBD=this->calculateLBD(&child1, tolerance);
            double right_LBD=this->calculateLBD(&child2, tolerance);

            if (left_LBD == INFINITY){
                if (right_LBD == INFINITY){
                    node->LBD=INFINITY; // if both child are infeasible, then the node is infeasible
                    std::cout<<"Variable index "<<iterator<<" strong branching detected infeasible node, skipping branching."<<std::endl;
                    return;
                }
                // reduce range
                node->first_stage_IX[iterator] = mc::Interval(branch_point,node->first_stage_IX[iterator].u());
                continue;
            }else if (right_LBD == INFINITY){
                // reduce range
                node->first_stage_IX[iterator] = mc::Interval(node->first_stage_IX[iterator].l(),branch_point);
                continue;
            }else{
                // both child are feasible
                if (left_LBD < original_LBD ){
                    left_LBD=original_LBD;
                }
                if (right_LBD < original_LBD){
                    right_LBD=original_LBD;
                }
                temp_weights.push_back(std::pair(left_LBD-original_LBD, right_LBD-original_LBD));
            }

        }else{
            double range_current=(node->second_stage_IX[iterator-first_stage_size].u() - node->second_stage_IX[iterator-first_stage_size].l());
            double range_initial=(node->branchheuristic.initial_second_stage_IX[iterator-first_stage_size].u()-node->branchheuristic.initial_second_stage_IX[iterator-first_stage_size].l());
            if (range_initial<1e-5 || range_current/range_initial < 1e-5){
                // if the initial range is too small, then skip strong branching on that variable
                temp_weights.push_back(std::pair(0,0));
                iterator++;
                continue;
            }


            xBBNode child3 = *node;
            xBBNode child4 = *node;
            double branch_point = (node->second_stage_IX[iterator-first_stage_size].l() + node->second_stage_IX[iterator-first_stage_size].u()) / 2.0;
            double range=branch_point - node->second_stage_IX[iterator-first_stage_size].l();
            child3.second_stage_IX[iterator-first_stage_size] = mc::Interval(child3.second_stage_IX[iterator-first_stage_size].l(), branch_point);
            child4.second_stage_IX[iterator-first_stage_size] = mc::Interval(branch_point, child4.second_stage_IX[iterator-first_stage_size].u());
            
            double left_LBD=this->calculateLBD(&child3, tolerance); 
            double right_LBD=this->calculateLBD(&child4, tolerance);

            if (left_LBD == INFINITY){
                if (right_LBD == INFINITY){
                    node->LBD=INFINITY; // if both child are infeasible, then the node is infeasible
                    std::cout<<"Variable index "<<iterator<<" strong branching detected infeasible node, skipping branching."<<std::endl;
                    return;
                }
                // reduce range
                node->second_stage_IX[iterator-first_stage_size] = mc::Interval(branch_point,node->second_stage_IX[iterator-first_stage_size].u());
                continue;
            }else if (right_LBD == INFINITY){

                // reduce range
                node->second_stage_IX[iterator-first_stage_size] = mc::Interval(node->second_stage_IX[iterator-first_stage_size].l(),branch_point);
                continue;
            }else{
                // both child are feasible
                if (left_LBD < original_LBD ){
                    left_LBD=original_LBD;
                }
                if (right_LBD < original_LBD){
                    right_LBD=original_LBD;
                }
                temp_weights.push_back(std::pair(left_LBD-original_LBD, right_LBD-original_LBD));       
            }


        }
        iterator++;
    }

    
    // there should be no infinity in any varibale weights update weights with lastest result
    for (int i=0;i<temp_weights.size();i++){
        //std::cout<<"Variable index "<<i<<"Left: "<<temp_weights[i].first+original_LBD<<", Right "<<temp_weights[i].second+original_LBD<<std::endl;
        if (i<first_stage_size){
            node->branchheuristic.updateWeights(i,temp_weights[i].first,temp_weights[i].second,
                node->first_stage_IX[i].u()-node->first_stage_IX[i].l(),USE_inside_weights::YES);
            node->strong_branching_storage[i].first = temp_weights[i].first+original_LBD;
            node->strong_branching_storage[i].second = temp_weights[i].second+original_LBD;
        }else{
            node->branchheuristic.updateWeights(i,temp_weights[i].first,temp_weights[i].second,
                node->second_stage_IX[i-first_stage_size].u()-node->second_stage_IX[i-first_stage_size].l(),USE_inside_weights::YES);
            node->strong_branching_storage[i].first = temp_weights[i].first+original_LBD;
            node->strong_branching_storage[i].second = temp_weights[i].second+original_LBD;
        }
    }
}
void insideAlgo::reliabilityProbe(xBBNode* node,double tolerance){
    const int n1=node->first_stage_IX.size();
    const int n=n1+node->second_stage_IX.size();
    const double original_LBD=node->LBD;
    this->probe_scores.assign(n,std::nan(""));
    // candidates: non-fixed variables with an unreliable pseudocost (all of them if probe_all)
    std::vector<std::pair<double,std::pair<int,int>>> cands; // (priority, (samples, var index))
    for (int i=0;i<n;i++){
        mc::Interval cur = i<n1 ? node->first_stage_IX[i] : node->second_stage_IX[i-n1];
        mc::Interval ini = i<n1 ? node->branchheuristic.initial_first_stage_IX[i] : node->branchheuristic.initial_second_stage_IX[i-n1];
        double range_initial=ini.u()-ini.l();
        if (range_initial<1e-5 || (cur.u()-cur.l())/range_initial<1e-5) continue; // variable effectively fixed
        bool reliable = (int)node->branchheuristic.inside_weights[i].size()>=this->reliability_eta
                        && node->branchheuristic.getPseudoCost(i,USE_inside_weights::YES)>0;
        if (reliable && !this->probe_all) continue;
        // candidates are ranked by pseudocost score; variables with no samples or a zero pseudocost get priority 0 (last, fewest samples first)
        int samples=node->branchheuristic.inside_weights[i].size();
        double pc = samples==0 ? 0.0 : node->branchheuristic.getPseudoCost(i,USE_inside_weights::YES);
        double priority = (cur.u()-cur.l())*pc;
        cands.push_back({priority,{samples,i}});
    }
    std::stable_sort(cands.begin(),cands.end(),[](const std::pair<double,std::pair<int,int>>& a,const std::pair<double,std::pair<int,int>>& b){
        if (a.first!=b.first) return a.first>b.first;
        return a.second.first<b.second.first; // fewer samples first
    });
    if (!this->probe_all && (int)cands.size()>this->max_probe_cands) cands.resize(this->max_probe_cands); // probe only the top candidates
    for (const auto& cand : cands){
        int i=cand.second.second;
        mc::Interval cur = i<n1 ? node->first_stage_IX[i] : node->second_stage_IX[i-n1];
        xBBNode left=*node, right=*node;
        double mid=(cur.l()+cur.u())/2.0;
        if (i<n1){
            left.first_stage_IX[i]=mc::Interval(cur.l(),mid);
            right.first_stage_IX[i]=mc::Interval(mid,cur.u());
        }else{
            left.second_stage_IX[i-n1]=mc::Interval(cur.l(),mid);
            right.second_stage_IX[i-n1]=mc::Interval(mid,cur.u());
        }
        double left_LBD=this->calculateLBD(&left,tolerance);
        double right_LBD=this->calculateLBD(&right,tolerance);
        if (left_LBD==INFINITY && right_LBD==INFINITY) continue; // node infeasible, normal branching will discover it
        // an infeasible half eliminates half the domain: score it as the largest possible gain
        double cap = (this->bestUBD!=INFINITY) ? this->bestUBD : original_LBD;
        double left_imp = left_LBD==INFINITY ? cap-original_LBD : std::max(left_LBD-original_LBD,0.0);
        double right_imp = right_LBD==INFINITY ? cap-original_LBD : std::max(right_LBD-original_LBD,0.0);
        double half=mid-cur.l();
        node->branchheuristic.updateWeights(i,left_imp,right_imp,half,USE_inside_weights::YES); // same range convention as branchNodeAtIdx
        double mu=node->branchheuristic.mu;
        this->probe_scores[i]=(cur.u()-cur.l())*(mu*std::max(left_imp,right_imp)+(1-mu)*std::min(left_imp,right_imp))/half;
    }
}

int insideAlgo::branchNodeAtIdx(NodeIt it,double tolerance) {
    xBBNode& cur=it->second;
    double original_LBD= cur.LBD;
    if (original_LBD==INFINITY){
        std::cout<<"Infeasible node detected, skipping strong branching."<<std::endl;
        return 0;
    }

    double range;
    //this->weirdstrongbranching(&(cur), tolerance);
    //this->strongbranching(&(cur), tolerance);
    // if (cur.LBD==INFINITY){
    //     std::cout<<"Infeasible node detected after strong branching, skipping branching."<<std::endl;
    //     return 0;
    // }
    bool probed=false;
    if (this->reliabilityBranching && cur.branchheuristic.strategy==BranchingStrategy::pseudo
        && this->sb_branch_count++ < this->sb_node_limit){ // strong branching only at the beginning of the tree; afterwards pure pseudocost history
        insideAlgo::StrongBranchingScope sb_scope; // probe LBD solves go to the sb_* counters
        bool saved_probe_all=this->probe_all;
        this->probe_all=true; // full strong branching in the initial phase
        this->reliabilityProbe(&(cur), tolerance);
        this->probe_all=saved_probe_all;
        probed=true;
    }
    int next_idx=this->next_node_id; this->next_node_id+=2;
    xBBNode child1 = cur; // Copy current node
    child1.node_id = next_idx; // Assign unique ID to child1
    next_idx++;
    xBBNode child2 = cur; // Copy current node
    child2.node_id = next_idx; // Assign unique ID to child2
    int branch_idx=0; // always assigned below (was =INFINITY, undefined behavior for int)

    branch_idx = cur.branchheuristic.getBranchingVarIndex(cur.first_stage_IX,cur.second_stage_IX);
    if (probed){ // probed variables compete with their fresh probe score, unprobed with their pseudocost score
        const std::vector<double>& sl=cur.branchheuristic.score_list;
        double best=-1;
        for (size_t i=0;i<this->probe_scores.size();i++){
            double sc = std::isnan(this->probe_scores[i]) ? (i<sl.size()? sl[i]:0.0) : this->probe_scores[i];
            if (sc>best){best=sc;branch_idx=i;}
        }
    }
    
    if(branch_idx<cur.first_stage_IX.size()){

        // first stage branching
        double branch_point = cur.branchheuristic.getBranchingPoint(branch_idx,cur.first_stage_IX,cur.second_stage_IX);
        range=branch_point-cur.first_stage_IX[branch_idx].l();
        child1.first_stage_IX[branch_idx] = mc::Interval(cur.first_stage_IX[branch_idx].l(), branch_point);
        child2.first_stage_IX[branch_idx] = mc::Interval(branch_point, cur.first_stage_IX[branch_idx].u());
      
    }else if(branch_idx>=cur.first_stage_IX.size()){
        
        // second stage branching

        double branch_point = cur.branchheuristic.getBranchingPoint(branch_idx,cur.first_stage_IX,cur.second_stage_IX);
        range=branch_point-cur.second_stage_IX[branch_idx-cur.first_stage_IX.size()].l();
        child1.second_stage_IX[branch_idx-cur.first_stage_IX.size()] = mc::Interval(cur.second_stage_IX[branch_idx-cur.first_stage_IX.size()].l(), branch_point);
        child2.second_stage_IX[branch_idx-cur.first_stage_IX.size()] = mc::Interval(branch_point, cur.second_stage_IX[branch_idx-cur.first_stage_IX.size()].u());
    
    }
    double before_LBD_time=insideAlgo::lbd_calculation_time;


    this->calculateLBD(&child1, tolerance);


    this->LBD_calculation_time_records.push_back(insideAlgo::lbd_calculation_time-before_LBD_time); // record LBD calculation time for child1
    double before_LBD_time2=insideAlgo::lbd_calculation_time;

    this->calculateLBD(&child2, tolerance);
    this->LBD_calculation_time_records.push_back(insideAlgo::lbd_calculation_time-before_LBD_time2); // record LBD calculation time for child2
    // note: child.UBD==INFINITY (inherited from a parent with no incumbent) says nothing about feasibility, only the LBD does

    if (child1.LBD<original_LBD){
        child1.LBD=original_LBD; // if child LBD is less than parent LBD, then set child LBD to parent LBD to avoid numerical issue

    }
    if (child2.LBD<original_LBD){
        child2.LBD=original_LBD; // if child LBD is less than parent LBD, then set child LBD to parent LBD to avoid numerical issue
    }

    if (child1.LBD != INFINITY){
        if (!this->ubd_root_only && ++this->ubd_node_counter % this->ubd_every_k_nodes == 0){ // local UBD solve only at every k-th child (the root is always solved)
            double parent_UBD=child1.UBD; this->calculateUBD(&child1, tolerance); child1.UBD=std::min(child1.UBD,parent_UBD); // keep the incumbent if the local solve fails
        }
    }else{
        child1.UBD=INFINITY;
    }
    if (child2.LBD != INFINITY){
        if (!this->ubd_root_only && ++this->ubd_node_counter % this->ubd_every_k_nodes == 0){ // local UBD solve only at every k-th child (the root is always solved)
            double parent_UBD=child2.UBD; this->calculateUBD(&child2, tolerance); child2.UBD=std::min(child2.UBD,parent_UBD); // keep the incumbent if the local solve fails
        }
    }else{
        child2.UBD=INFINITY;
    }

    if (child1.LBD == INFINITY){
        // left child is infeasible, right child infeasible
        if (child2.LBD == INFINITY){
            // no need to update heuristic if both child are infeasible
            this->activeNodes.erase(it);
            return branch_idx;
        }else{
            // left child is infeasible, right child improve

            if (this->bestUBDforInfinity && this->bestUBD!=INFINITY){ // if bestUBDforInfinity is true and bestUBD is not infinity, then we can update heuristic with bestUBD, otherwise we cannot update heuristic with bestUBD because it is infinity which will cause numerical issue

                child1.branchheuristic.updateWeights(branch_idx,
                    this->bestUBD-original_LBD, (child2.LBD - original_LBD),range,USE_inside_weights::YES); // set to bestUBD of this subproblem to avoid infitinity pseducost update
                child2.branchheuristic.updateWeights(branch_idx,
                    this->bestUBD-original_LBD, (child2.LBD - original_LBD),range,USE_inside_weights::YES);
            }else{
                child1.branchheuristic.updateWeights(branch_idx,
                    0, (child2.LBD - original_LBD),range,USE_inside_weights::YES);
                child2.branchheuristic.updateWeights(branch_idx,
                    0, (child2.LBD - original_LBD),range,USE_inside_weights::YES);
            }
        }
        
    }else if (child2.LBD == INFINITY){
        // right child is infeasible, left child improve
        if (this->bestUBDforInfinity && this->bestUBD!=INFINITY){
            child1.branchheuristic.updateWeights(branch_idx,
            (child1.LBD - original_LBD), this->bestUBD-original_LBD,range,  USE_inside_weights::YES); // set to bestUBD of this subproblem to avoid infitinity pseducost update
            child2.branchheuristic.updateWeights(branch_idx,
            (child1.LBD - original_LBD), this->bestUBD-original_LBD,range,USE_inside_weights::YES);
        }else{

            child1.branchheuristic.updateWeights(branch_idx,
                (child1.LBD - original_LBD), 0,range,USE_inside_weights::YES); 
            child2.branchheuristic.updateWeights(branch_idx,
                (child1.LBD - original_LBD), 0,range,USE_inside_weights::YES);
        }
    }else{
        // both child are feasible
        child1.branchheuristic.updateWeights(branch_idx,
            (child1.LBD - original_LBD), (child2.LBD - original_LBD),range,USE_inside_weights::YES);
        child2.branchheuristic.updateWeights(branch_idx,
            (child1.LBD - original_LBD), (child2.LBD - original_LBD),range,USE_inside_weights::YES);
    }


    this->LBD_values_records.push_back(child1.LBD); // record LBD value for child1
    this->LBD_values_records.push_back(child2.LBD); // record LBD value
    this->activeNodes.erase(it); // cur dangles from here on
    this->insertNode(std::move(child1));
    this->insertNode(std::move(child2));
    return branch_idx;
}
// d_s is linear, so the same expression goes into the relaxation and into the global Gurobi solve
void insideAlgo::addHsToLP(const xBBNode& node,IloEnv& env,IloModel& model,IloObjective& obj,IloNumVarArray& x){
    if (this->hs_term.empty()) return;
    for (size_t i=0;i<this->hs_term.slope.size();i++) obj.setLinearCoef(x[i],this->hs_term.slope[i]);
    obj.setConstant(this->hs_term.constant);
}
void insideAlgo::addHsToMINLP(GRBModel& grbmodel){
    if (this->hs_term.empty()) return;
    grbmodel.update();
    GRBLinExpr expr=this->hs_term.constant;
    for (size_t i=0;i<this->hs_term.slope.size();i++) expr+=this->hs_term.slope[i]*grbmodel.getVarByName("x"+std::to_string(i));
    GRBVar d=grbmodel.addVar(-GRB_INFINITY,GRB_INFINITY,1.0,GRB_CONTINUOUS,"hs");
    grbmodel.addConstr(d==expr);
}
double insideAlgo::calculateLBD(xBBNode* node,double tolerance,bool verbose) {
    if (insideAlgo::in_strong_branching){
        insideAlgo::sb_lbd_calculation_count++;
    }else{
        insideAlgo::lbd_calculation_count++;
    }
    this->model->scenario_name = node->scenario_name;
    this->model->first_stage_IX = node->first_stage_IX;
    this->model->second_stage_IX = node->second_stage_IX;
    this->model->clearDAG(); // remove the previous DAG to avoid interference
    if (!this->solvefullModel){
        this->model->buildDAG();
    }else{
        this->model->buildFullModelDAG();
    }
    try{
        ILOSTLBEGIN
        IloEnv env;
        if (!verbose){
            env.setOut(env.getNullStream());
            env.setWarning(env.getNullStream());
        }
        IloModel cplexmodel(env);
        IloRangeArray c(env);
        IloObjective obj (env);
        IloNumVarArray x(env);
        this->model->generateLP(&env,&cplexmodel,&c,&obj,&x);
        this->addHsToLP(*node,env,cplexmodel,obj,x);
        IloCplex cplex(cplexmodel);
        cplex.setParam(IloCplex::Param::ClockType, 2);
        cplex.setParam(IloCplex::Param::Simplex::Tolerances::Optimality, 1e-4);
        cplex.setParam(IloCplex::Param::Simplex::Tolerances::Feasibility, 1e-4);
        cplex.setParam(IloCplex::Param::Read::Scale, 1);
        //cplex.setParam(IloCplex::Param::RootAlgorithm, IloCplex::Barrier);
        cplex.setParam(IloCplex::AggInd, false);
        cplex.setParam(IloCplex::Param::SolutionType, 2);

        //cplex.exportModel("/Users/jyang872/Desktop/CrappySolver/test.lp"); // please delete
        auto start = std::chrono::high_resolution_clock::now();
        cplex.solve();
        auto end = std::chrono::high_resolution_clock::now();
        std::chrono::duration<double> elapsed = end - start;
        if (insideAlgo::in_strong_branching){
            insideAlgo::sb_lbd_calculation_time += elapsed.count();
        }else{
            insideAlgo::lbd_calculation_time += elapsed.count();
        }
        if (cplex.getStatus() == IloAlgorithm::Optimal) {
            node->LBD= cplex.getObjValue();
            IloNumArray vals(env);
            cplex.getValues(vals, x);

            std::vector<double> solution(vals.getSize());
            for (IloInt i = 0; i < node->second_stage_IX.size()+node->first_stage_IX.size(); ++i) {
                //std::cout<<"Variable "<<i<<": "<<vals[i]<<std::endl; // please delete
                solution[i] = vals[i];
            }
            vals.end(); 
            node->branchheuristic.LBD_opt_pt=solution; // store the optimal solution for LBD calculation
            
        }else if (cplex.getStatus() == IloAlgorithm::Infeasible) {
            node->LBD=INFINITY; // assign big number for infeasibility
                        // ── Conflict Refiner ──────────────────────────────────────────────
            // cplex.setOut(std::cout);
            // IloConstraintArray conflicts(env);
            // IloNumArray priorities(env);
            
            // for (IloInt i = 0; i < c.getSize(); ++i) { conflicts.add(c[i]); priorities.add(1.0); }

            // if (cplex.refineConflict(conflicts, priorities)) {
            //     std::cerr << "===== CONFLICT REPORT =====\n";
 
            //     for (IloInt i = 0; i < c.getSize(); ++i) {
            //         auto st = cplex.getConflict(c[i]);
            //         if (st == IloCplex::ConflictMember || st == IloCplex::ConflictPossibleMember)
            //             std::cerr << "  CON [" << i+1 << "] " << (c[i].getName() ? c[i].getName() : "?")
            //                     << " lb=" << c[i].getLB() << " ub=" << c[i].getUB() << "\n";
            //     }
            //     std::cerr << "===========================\n";
            // } else {
            //     std::cerr << "[ConflictRefiner] Could not identify conflict (likely numerical).\n";
            // }
            // ─────────────────────────────────────────────────────────────────
        } else if (cplex.getStatus() == IloAlgorithm::InfeasibleOrUnbounded) {
            node->LBD = INFINITY;
        }
        env.end();
    } catch (IloException& e) {
        std::cerr << "CPLEX exception: " << e << "\n";
    }

    return node->LBD;


    // GUROBI LBD calculation
    // insideAlgo::lbd_calculation_count++;
    // this->model->scenario_name = node->scenario_name;
    // this->model->first_stage_IX = node->first_stage_IX;
    // this->model->second_stage_IX = node->second_stage_IX;
    // this->model->clearDAG(); // remove the previous DAG to avoid interference
    // if (!this->solvefullModel) {
    //     this->model->buildDAG();
    // } else {
    //     this->model->buildFullModelDAG();
    // }
    // try {
    //     GRBEnv env(true);

    //     if (!verbose) {
    //         env.set(GRB_IntParam_OutputFlag, 0);
    //     }
    //     env.set(GRB_IntParam_OutputFlag, 0);
    //     env.set(GRB_IntParam_LogToConsole, 0); // please delete
    //     env.start();

    //     GRBModel grb_model(env);
    //     std::vector<GRBVar> x;
    //     this->model->generateLP(&env, &grb_model, &x);

    //     // Parameter equivalents to the CPLEX settings above
    //     grb_model.set(GRB_IntParam_Method, -1);           // let Gurobi pick root algorithm (analogous to leaving RootAlgorithm default/commented)
    //     grb_model.set(GRB_DoubleParam_OptimalityTol, 1e-4);
    //     grb_model.set(GRB_DoubleParam_FeasibilityTol, 1e-4);
    //     grb_model.set(GRB_IntParam_ScaleFlag, 3);          // ~ IloCplex::Param::Read::Scale
    //     grb_model.set(GRB_IntParam_Aggregate, 0);          // ~ IloCplex::AggInd = false
    //     grb_model.set(GRB_IntParam_NumericFocus, 3);           // ~ IloCplex::AggInd = false (no presolve)
 

    //     grb_model.write("/Users/jyang872/Desktop/CrappySolver/test.lp"); // please delete

    //     auto start = std::chrono::high_resolution_clock::now();
    //     grb_model.optimize();
    //     auto end = std::chrono::high_resolution_clock::now();
    //     std::chrono::duration<double> elapsed = end - start;
    //     insideAlgo::lbd_calculation_time += elapsed.count();

    //     int status = grb_model.get(GRB_IntAttr_Status);
    //     if (status == GRB_OPTIMAL) {
    //         node->LBD = grb_model.get(GRB_DoubleAttr_ObjVal);

    //         std::vector<double> solution(x.size());
    //         for (size_t i = 0; i < node->second_stage_IX.size() + node->first_stage_IX.size(); ++i) {
    //             //std::cout << "Variable " << i << ": " << x[i].get(GRB_DoubleAttr_X) << std::endl; // please delete
    //             solution[i] = x[i].get(GRB_DoubleAttr_X);
    //         }
    //         node->branchheuristic.LBD_opt_pt = solution; // store the optimal solution for LBD calculation

    //     } else if (status == GRB_INFEASIBLE) {
    //         node->LBD = INFINITY; // assign big number for infeasibility
    //         // ── Conflict Refiner (IIS) ──────────────────────────────────────────
    //         // grb_model.computeIIS();
    //         // std::cerr << "===== CONFLICT REPORT =====\n";
    //         // for (auto& constr : grb_model.getConstrs()) {
    //         //     if (constr.get(GRB_IntAttr_IISConstr)) {
    //         //         std::cerr << "  CON " << constr.get(GRB_StringAttr_ConstrName) << "\n";
    //         //     }
    //         // }
    //         // std::cerr << "===========================\n";
    //         // ─────────────────────────────────────────────────────────────────
    //     } else if (status == GRB_INF_OR_UNBD) {
    //         node->LBD = INFINITY;
    //     }

    // } catch (GRBException& e) {
    //     std::cerr << "Gurobi exception: " << e.getErrorCode() << ": " << e.getMessage() << "\n";
    // }

    // return node->LBD;


}
double insideAlgo::calculateUBD(xBBNode* node,double tolerance) {
    insideAlgo::ubd_calculation_count++;
    this->last_ubd_proved_infeasible=false;
    // adds the elapsed time of this call to the total on every exit path
    // also records the node's UBD into incumbentUBD on every exit path
    struct UBDTimer {
        std::chrono::high_resolution_clock::time_point start=std::chrono::high_resolution_clock::now();
        insideAlgo* algo; xBBNode* node;
        UBDTimer(insideAlgo* a,xBBNode* n):algo(a),node(n){}
        ~UBDTimer(){
            std::chrono::duration<double> elapsed=std::chrono::high_resolution_clock::now()-start;
            insideAlgo::ubd_calculation_time+=elapsed.count();
            if (node->UBD<algo->incumbentUBD){
                algo->incumbentUBD=node->UBD;
                if (node->UBD_solution.size()==node->first_stage_IX.size()+node->second_stage_IX.size()) algo->incumbent_x=node->UBD_solution;
                else algo->incumbent_x.clear();
            }
        }
    } ubd_timer(this,node);

    // if (this->solvefullModel){
    //     // if solvefullModel is true, we solve the full MINLP to get the UBD, otherwise we just use the provided UBD for this node
    //     // used for nodecomposition approach only
    //     node->UBD = this->provided_UBD;
    //     return this->provided_UBD;
    // }

    this->model->scenario_name = node->scenario_name;
    this->model->first_stage_IX = node->first_stage_IX;
    this->model->second_stage_IX = node->second_stage_IX;
    this->model->clearDAG(); // remove the previous DAG to avoid interference
    if (!this->solvefullModel){
        this->model->buildDAG();
    }else{
        this->model->buildFullModelDAG();
    }

    if (this->ubd_solver == UBDSolver::IPOPT){
        if (!this->hs_term.empty()) throw std::runtime_error("h_s needs UBDSolver::GUROBI: the term is not added to the Ipopt problem");
        Ipopt::SmartPtr<Ipopt::TNLP> mynlp = this->model->clone();
        STModel* sm = dynamic_cast<STModel*>(Ipopt::GetRawPtr(mynlp));

        Ipopt::SmartPtr<Ipopt::IpoptApplication> app = IpoptApplicationFactory();
        app->Options()->SetNumericValue("tol", 1e-4);           // Optimality tolerance
        app->Options()->SetNumericValue("constr_viol_tol", 1e-4);  // Constraint feasibility
        app->Options()->SetNumericValue("compl_inf_tol", 1e-4);    // Complementarity tolerance
        app->Options()->SetIntegerValue("print_level", 0);
        app->Options()->SetIntegerValue("max_iter", 10000); 
        app->Options()->SetStringValue("sb", "yes");
        app->Options()->SetStringValue("hessian_approximation", "limited-memory");
        app->Options()->SetStringValue("mu_strategy", "adaptive");


        //app->Options()->SetStringValue("output_file", "/Users/jyang872/Desktop/CrappySolver/ipopt.out");
        Ipopt::ApplicationReturnStatus status;
        status = app->Initialize();
        if( status != Ipopt::Solve_Succeeded )
        {
            std::cout << std::endl << std::endl << "*** Error during initialization!" << std::endl;
            throw std::runtime_error("Error during IPOPT initialization");

        }

        // Ask Ipopt to solve the problem
        status = app->OptimizeTNLP(mynlp);

        if( status == Ipopt::Solve_Succeeded )
        {
            node->UBD = sm->solution.f[0];

            // <--------------- print solution
            int i=0;
            node->UBD_solution.clear();
            for (auto v: sm->solution.x) {
                node->UBD_solution.push_back(v);
                //std::cout <<"mc::Interval ("<<v<<","<<v<<"), // x["<<i<<"]"<<std::endl;
                i++;
            }


            return node->UBD;
        }
        else if (status == Ipopt::Infeasible_Problem_Detected)
        {
            node->UBD = INFINITY;
            return node->UBD;
        }
        node->UBD = INFINITY; // any other Ipopt status: no usable local solution
        return node->UBD;
    }else if (this->ubd_solver == UBDSolver::GUROBI){
        GRBEnv env = GRBEnv(true); // empty environemtn to turn off annoying Gurobi output
        env.set(GRB_IntParam_OutputFlag, 0);
        env.set(GRB_IntParam_LogToConsole, 0); // please delete
        env.start();
        try {
            GRBModel grbmodel = GRBModel(env);
            this->model->generateMINLP(&grbmodel);
            this->addHsToMINLP(grbmodel);
            grbmodel.set(GRB_IntParam_NonConvex, 2);
            grbmodel.set(GRB_DoubleParam_OptimalityTol, 1e-4);
            grbmodel.set(GRB_DoubleParam_FeasibilityTol, 1e-4); // tightened from 1e-4 so the global UBD solve returns a near-identical incumbent across machines/Gurobi versions
            grbmodel.set(GRB_DoubleParam_MIPGap, 1e-6); // tightened from 1e-5
            grbmodel.set(GRB_DoubleParam_TimeLimit, 60.0);

            grbmodel.optimize();

            int status = grbmodel.get(GRB_IntAttr_Status);

            if (status == GRB_OPTIMAL || status == GRB_TIME_LIMIT || status == GRB_SUBOPTIMAL) {
                double objval = grbmodel.get(GRB_DoubleAttr_ObjVal);
                node->UBD = objval;
                node->UBD_solution.clear();
                // std::cout << "Optimized solution values: "<<objval<<std::endl;
                for (int i = 0; i <node->first_stage_IX.size()+node->second_stage_IX.size(); ++i) {
                    std::string auxName = "x" + std::to_string(i);
        
                    GRBVar auxVar = grbmodel.getVarByName(auxName);
                    double value = auxVar.get(GRB_DoubleAttr_X);
                    node->UBD_solution.push_back(value);
                    //std::cout <<"mc::Interval ("<<value<<","<<value<<"), // x["<<i<<"]"<<std::endl;

                }

                return objval;
            }

            // Gurobi solves the nonconvex model globally, so INFEASIBLE / INF_OR_UNBD (all variables are boxed, so "unbounded" cannot occur)
            // proves that this box holds no feasible point
            this->last_ubd_proved_infeasible=(status==GRB_INFEASIBLE || status==GRB_INF_OR_UNBD);
            if (status == GRB_INFEASIBLE) {
                //std::cerr<<"Gurobi model infeasible (status=" + std::to_string(status) + ").\n";
            } else if (status == GRB_UNBOUNDED) {
                //std::cerr<<"Gurobi model unbounded (status=" + std::to_string(status) + ").\n";
            }else {
                //std::cerr<<"Gurobi optimization ended with status " + std::to_string(status) + ".\n";
            }
        } catch (GRBException& e) {
            std::cerr << "Gurobi exception: code=" << e.getErrorCode() << " message=" << e.getMessage() << std::endl;
        }

        node->UBD = INFINITY;
        return INFINITY;
    }else{
        throw std::runtime_error("Unsupported UBD solver");
    }
}
void insideAlgo::printFirstStageIX(xBBNode* node){
    //leave empty for inside algo since we don't have first stage IX record for inside algo, we can add this in the future if needed
    for (const auto& interval : node->first_stage_IX) {
        std::cout<<"mc::Interval ("<<interval.l()<<","<<interval.u()<<"), "<<std::endl;
    }
    std::cout<<std::endl;
}
void insideAlgo::printSecondStageIX(xBBNode* node){
    int i = 0;
    for (const auto& interval : node->second_stage_IX) {
        std::cout<<"mc::Interval ("<<interval.l()<<","<<interval.u()<<"), // x["<<i<<"]"<<std::endl;
        i++;
    }
    std::cout<<std::endl;
}

void insideAlgo::weirdstrongbranching(xBBNode* node,double tolerance){
    node->strong_branching_storage.clear();
    node->strong_branching_storage.resize(node->first_stage_IX.size()+node->second_stage_IX.size());
    int first_stage_size=node->first_stage_IX.size();
    int second_stage_size=node->second_stage_IX.size();
    double original_LBD=node->LBD;
    double original_UBD=node->UBD;
    int iterator=0;
    std::vector<std::pair<double,double>> temp_weights;
    // continue SB until no variable has infinity weight
    while (iterator < first_stage_size+second_stage_size) {
        if (iterator<first_stage_size) {
            if (node->first_stage_IX[iterator].u() - node->first_stage_IX[iterator].l() < 1e-5){
                // if that variable is fixed then skip strong branching on that variable
                temp_weights.push_back(std::make_pair(0, 0));
                iterator++;
                continue;
            }

            xBBNode child1 = *node;
            double branch_point = (node->first_stage_IX[iterator].l() + node->first_stage_IX[iterator].u()) / 2.0;
            double range=(node->first_stage_IX[iterator].u() - node->first_stage_IX[iterator].l())*0.1;
            child1.first_stage_IX[iterator] = mc::Interval(branch_point-0.5*range, branch_point+0.5*range);
            
            double left_LBD = this->calculateLBD(&child1, tolerance);
            
            if (left_LBD == INFINITY){
                temp_weights.push_back(std::make_pair(this->bestUBD-original_LBD, this->bestUBD-original_LBD));
                iterator++;
                continue; // if child is infeasible, then skip this variable
            }

            temp_weights.push_back(std::make_pair(left_LBD-original_LBD, left_LBD-original_LBD));

            
        }else{
            // second stage variable strong branching
            if (node->second_stage_IX[iterator-first_stage_size].u() - node->second_stage_IX[iterator-first_stage_size].l() < 1e-5){
                // if that variable is fixed then skip strong branching on that variable
                temp_weights.push_back(std::make_pair(0, 0));                
                iterator++;
                continue;
            }
            xBBNode child3 = *node;
            double branch_point = (node->second_stage_IX[iterator-first_stage_size].l() + node->second_stage_IX[iterator-first_stage_size].u()) / 2.0;
            double range=(node->second_stage_IX[iterator-first_stage_size].u()- node->second_stage_IX[iterator-first_stage_size].l())*0.1;
            child3.second_stage_IX[iterator-first_stage_size] = mc::Interval(branch_point-0.5*range, branch_point+0.5*range);
            
            double left_LBD=this->calculateLBD(&child3, tolerance); 


            if (left_LBD == INFINITY){
                temp_weights.push_back(std::make_pair(this->bestUBD-original_LBD, this->bestUBD-original_LBD));
                iterator++;
                continue; // if child is infeasible, then skip this variable
            }

            temp_weights.push_back(std::make_pair(left_LBD-original_LBD, left_LBD-original_LBD));

            
        }

        iterator++;
    }
    for (int i=0;i<temp_weights.size();i++){
        //std::cout<<"Variable index "<<i<<"Left: "<<temp_weights[i].first+original_LBD<<", Right "<<temp_weights[i].second+original_LBD<<std::endl;
        if (i<first_stage_size){
            node->branchheuristic.updateWeights(i,temp_weights[i].first,temp_weights[i].second,
                node->first_stage_IX[i].u()-node->first_stage_IX[i].l(),USE_inside_weights::YES);

        }else{
            node->branchheuristic.updateWeights(i,temp_weights[i].first,temp_weights[i].second,
                node->second_stage_IX[i-first_stage_size].u()-node->second_stage_IX[i-first_stage_size].l(),USE_inside_weights::YES);

        }
    }
}



double insideAlgo::solve(double tolerance) {
    std::cout<<"Solving scenario: "<<static_cast<int>(this->scenario_name)<<std::endl;
    // snapshot so that an infeasible scenario contributes nothing to the LBD count/time
    const int solve_start_lbd_calculation_count=insideAlgo::lbd_calculation_count;
    const double solve_start_lbd_calculation_time=insideAlgo::lbd_calculation_time;
    // a failed local solve (max iterations, local infeasibility) is not a proof of infeasibility: only the LBD can prove it,
    // so with no incumbent yet we carry on with bestUBD=INFINITY and let the children's Ipopt solves find one
    this->bestUBD = this->calculateUBD(&(this->rootNode()), tolerance);
    if (this->last_ubd_proved_infeasible){ // Gurobi (global) says the root box has no feasible point: the scenario is infeasible here, skip the LBD and the whole tree
        std::cout<<"Scenario "<<static_cast<int>(this->scenario_name)<<" is infeasible at root node (Gurobi infeasible)."<<std::endl;
        return INFINITY;
    }
    double before_root_lbd_calculation_time=insideAlgo::lbd_calculation_time;

    this->worstLBD = this->calculateLBD(&(this->rootNode()), tolerance);
    this->rekeyRoot(); // key must follow the freshly computed root LBD
    this->LBD_values_records.push_back(this->rootNode().LBD); // record LBD value for root node
    this->LBD_calculation_time_records.push_back(insideAlgo::lbd_calculation_time - before_root_lbd_calculation_time); // record LBD calculation time for root node

    double gap = (this->bestUBD - this->worstLBD); // absolute gap calculation for inner layer
    if (gap < tolerance){
        std::cout<<"Scenario "<<static_cast<int>(this->scenario_name)<<" terminated at root node with gap: "<<gap<<std::endl;
        return this->worstLBD;
    }
    if (this->worstLBD==INFINITY){ // root relaxation infeasible: the scenario is infeasible on this box
        std::cout<<"Scenario "<<static_cast<int>(this->scenario_name)<<" is infeasible at root node."<<std::endl;
        insideAlgo::lbd_calculation_count=solve_start_lbd_calculation_count;
        insideAlgo::lbd_calculation_time=solve_start_lbd_calculation_time;
        return INFINITY;
    }

    // strong branching
    if (this->rootNode().branchheuristic.strategy==BranchingStrategy::pseudo){
        insideAlgo::StrongBranchingScope sb_scope; // LBD solves in here go to the sb_* counters
        std::cout<<"========================================"<<std::endl;
        std::cout<<"Started Inside Strong Branching"<<std::endl;

        auto start = std::chrono::high_resolution_clock::now();
        this->strongbranching(&(this->rootNode()), tolerance);
        this->rekeyRoot(); // strong branching may change the root LBD
        //this->weirdstrongbranching(&(this->rootNode()), tolerance);  //PLEASE DELETE
        auto end = std::chrono::high_resolution_clock::now();
        std::chrono::duration<double> elapsed = end - start;
        std::cout<<"Finished Inside Strong Branching"<<std::endl;
        std::cout<<"========================================"<<std::endl;
    }else{
        std::cout<<"========================================"<<std::endl;}

    if (this->rootNode().LBD == INFINITY){ // in rare case when strong branching detects infeasibility
        std::cout<<"Scenario "<<static_cast<int>(this->scenario_name)<<" is infeasible after strong branching at root node."<<std::endl;
        return INFINITY;
    }



    // OFFICIAL SOLVING LOOP
    this->iterations = 0;

    while (gap >= tolerance) {

        if (this->activeNodes.empty()) {
            break;
        }
        auto idx = this->getWorstNodeIt();
        int branch_var_idx= this->branchNodeAtIdx( idx,tolerance);
        this->worstLBD = this->getWorstLBD();
        this->bestUBD = this->incumbentUBD;
        if (this->worstLBD>this->bestUBD){
            return this->bestUBD;
            //throw std::runtime_error("Warning: Worst LBD is greater than best UBD, this should not happen, there might be a bug in the code");
        }

        this->fathomNodes(this->bestUBD);
        this->worstLBD = this->getWorstLBD();
        this->bestUBD = this->incumbentUBD;
        this->LBD_values_records.push_back(this->worstLBD); // record LBD value for worst node
        if (this->worstLBD==INFINITY){
            return this->incumbentUBD; // every node fathomed: the incumbent is optimal within tolerance (INFINITY only if no feasible point was ever found)
        }



        gap = (this->bestUBD - this->worstLBD); // absolute gap calculation for inner layer 

        //std::cout<<"Inside Iteration "<<this->iterations<<": Current UBD: "<<this->bestUBD<<", LBD: "<<this->worstLBD<<", AbsGap: "<<gap<<"Tol: "<<tolerance<<std::endl;
        //std::cout<<"Total LBD calculations: "<<insideAlgo::lbd_calculation_count<<std::endl;
        //std::cout<<"Total LBD calculation time: "<<insideAlgo::lbd_calculation_time<<std::endl;
        this->iterations++;
        if (gap >= tolerance && this->iterations >= this->max_inner_iterations){
            std::cout<<"Scenario "<<static_cast<int>(this->scenario_name)<<" hit the inner iteration cap ("<<this->max_inner_iterations
                     <<") without converging: returning LBD "<<this->worstLBD<<" (UBD "<<this->bestUBD<<", gap "<<gap<<")."<<std::endl;

            return this->worstLBD; // a valid lower bound; bestUBD could overestimate the scenario optimum and, once inherited, cut off the global optimum
        }
    }

    std::cout<<"Scenario "<<static_cast<int>(this->scenario_name)<<" terminated after "<<iterations<<" iterations."<<std::endl;
    return this->worstLBD;

}
bool insideAlgo::OBBT(xBBNode* node,double tolerance){

    int var_idx=0;
    while (var_idx < node->first_stage_IX.size()+node->second_stage_IX.size()){


        if (var_idx<node->first_stage_IX.size()){
            double range_current=node->first_stage_IX[var_idx].u()-node->first_stage_IX[var_idx].l();
            double range_original=node->branchheuristic.initial_first_stage_IX[var_idx].u()-node->branchheuristic.initial_first_stage_IX[var_idx].l();
            if (range_original<1e-6 || range_current/range_original < 1e-4){
                // if that variable is fixed then skip OBBT on that variable
                var_idx++;
                continue;
            }
        }else{
            double range_current=node->second_stage_IX[var_idx-node->first_stage_IX.size()].u()-node->second_stage_IX[var_idx-node->first_stage_IX.size()].l();
            double range_original=node->branchheuristic.initial_second_stage_IX[var_idx-node->first_stage_IX.size()].u()-node->branchheuristic.initial_second_stage_IX[var_idx-node->first_stage_IX.size()].l();
            if (range_original<1e-6 || range_current/range_original < 1e-4){
                // if that variable is fixed then skip OBBT on that variable
                var_idx++;
                continue;
            }
        }

        if (this->getOBBTbounds_upper(node, var_idx)&&this->getOBBTbounds_lower(node, var_idx)){
            var_idx++;
        }
        else{
            node->LBD = INFINITY; // if the lower bound is greater than the upper bound, then the node is infeasible
            return false; // if the node is infeasible, then we can stop OBBT
        }

    }


    return true;

}
// bool insideAlgo::getOBBTbounds_lower(xBBNode* node, int var_idx){
//     xBBNode node_copy = *node; // make a copy of the node to avoid modifying the original node in case of infeasibility
//     bool node_is_valid = this->validitycheck(node);
//     this->model->scenario_name = node->scenario_name;
//     this->model->first_stage_IX = node->first_stage_IX;
//     this->model->second_stage_IX = node->second_stage_IX;
//     this->model->clearDAG(); // remove the previous DAG to avoid interference
//     if (!this->solvefullModel){
//         this->model->buildDAG();
//     }else{
//         this->model->buildFullModelDAG();
//     }

//     ILOSTLBEGIN
//     IloEnv env;
//     env.setOut(env.getNullStream());
//     env.setWarning(env.getNullStream());
//     IloModel cplexmodel(env);
//     IloRangeArray c(env);
//     IloObjective obj (env);
//     IloNumVarArray x(env);

//     this->model->generateLP(&env,&cplexmodel,&c,&obj,&x);
//     IloCplex cplex(cplexmodel);
//     cplex.setParam(IloCplex::Param::ClockType, 2);
//     cplex.setParam(IloCplex::Param::Simplex::Tolerances::Optimality, 1e-6);
//     cplex.setParam(IloCplex::Param::Simplex::Tolerances::Feasibility, 1e-4);
//     cplex.setParam(IloCplex::Param::Read::Scale, 1);
//     cplex.setParam(IloCplex::AggInd, false);
//     //cplex.setParam(IloCplex::Param::RootAlgorithm, IloCplex::Barrier);
//     cplex.setParam(IloCplex::Param::SolutionType, 2); 

//     IloExpr obj_cons(env);
//     obj_cons+=x[x.getSize()-1]; // objective is always the last variable in our construction
//     cplexmodel.add(obj_cons <= node->UBD*1.01); // add objective constraint to the model
//     obj_cons.end();
    
//     IloExpr objExpr_lower(env);
//     objExpr_lower += (x)[var_idx];    // objective is always the last variable in our construction
//     obj.setExpr(objExpr_lower);
//     objExpr_lower.end();
//     obj.setSense(IloObjective::Minimize);

//     cplex.setOut(env.getNullStream());
//     cplex.exportModel("/Users/jyang872/Desktop/CrappySolver/test.lp"); // please delete

//     cplex.solve();
//     double tolerance=1e-2;
//     if (cplex.getStatus() == IloAlgorithm::Optimal) {
//         double lower_candidate = cplex.getObjValue()-tolerance; // subtract tolerance to avoid numerical issue
//         if (var_idx < node->first_stage_IX.size()) {
//             if (lower_candidate <= node->first_stage_IX[var_idx].u()){
//                 node->first_stage_IX[var_idx].l() = std::max(node->first_stage_IX[var_idx].l(), lower_candidate-tolerance);
//             } else { // this means either bug or degenerate bound
//                 if (std::abs(lower_candidate - node->first_stage_IX[var_idx].u()) < tolerance){ // correct for numerical issue
//                     node->first_stage_IX[var_idx].l() = node->first_stage_IX[var_idx].u();
//                 } else {
//                     throw std::runtime_error("Error: OBBT made the node invalid, this should not happen");
//                 }
//             }
//             if (node_is_valid && !this->validitycheck(node)){
//                 throw std::runtime_error("Error: OBBT made the node invalid, this should not happen");
//             }
//         }else{
//             if (lower_candidate <= node->second_stage_IX[var_idx - node->first_stage_IX.size()].u()){
//                 node->second_stage_IX[var_idx - node->first_stage_IX.size()].l() = std::max(node->second_stage_IX[var_idx - node->first_stage_IX.size()].l(), lower_candidate-tolerance);
//             } else { // this means either bug or degenerate bound
//                 if (std::abs(lower_candidate - node->second_stage_IX[var_idx - node->first_stage_IX.size()].u()) < tolerance){ // correct for numerical issue
//                     node->second_stage_IX[var_idx - node->first_stage_IX.size()].l() = node->second_stage_IX[var_idx - node->first_stage_IX.size()].u();
//                 } else {
//                     throw std::runtime_error("Error: OBBT made the node invalid, this should not happen");
//                 }
//             }
//             if (node_is_valid && !this->validitycheck(node)){
//                 throw std::runtime_error("Error: OBBT made the node invalid, this should not happen");
//             }
//         }
//     } else {
//         node->LBD = INFINITY; // if the lower bound is greater than the upper bound, then the node is infeasible
//         env.end();
//         return false;
//     }
//     env.end();
//     return true;
// }
// bool insideAlgo::getOBBTbounds_upper(xBBNode* node, int var_idx){
//     xBBNode node_copy = *node; // make a copy of the node to avoid modifying the original node in case of infeasibility
//     bool node_is_valid = this->validitycheck(node);
//     this->model->scenario_name = node->scenario_name;
//     this->model->first_stage_IX = node->first_stage_IX;
//     this->model->second_stage_IX = node->second_stage_IX;
//     this->model->clearDAG(); // remove the previous DAG to avoid interference
//     if (!this->solvefullModel){
//         this->model->buildDAG();
//     }else{
//         this->model->buildFullModelDAG();
//     }

//     ILOSTLBEGIN
//     IloEnv env;
//     env.setOut(env.getNullStream());
//     env.setWarning(env.getNullStream());
//     IloModel cplexmodel(env);
//     IloRangeArray c(env);
//     IloObjective obj (env);
//     IloNumVarArray x(env);

//     this->model->generateLP(&env,&cplexmodel,&c,&obj,&x);
//     IloCplex cplex(cplexmodel);
//     cplex.setParam(IloCplex::Param::ClockType, 2);
//     cplex.setParam(IloCplex::Param::Simplex::Tolerances::Optimality, 1e-6);
//     cplex.setParam(IloCplex::Param::Simplex::Tolerances::Feasibility, 1e-4);
//     cplex.setParam(IloCplex::Param::Read::Scale, 1);
//     cplex.setParam(IloCplex::AggInd, false);
//     //cplex.setParam(IloCplex::Param::RootAlgorithm, IloCplex::Barrier);
//     cplex.setParam(IloCplex::Param::SolutionType, 2); 
//     IloExpr obj_cons(env);
//     obj_cons+=x[x.getSize()-1]; // objective is always the last variable in our construction
//     cplexmodel.add(obj_cons <= node->UBD*1.01); // add objective constraint to the model
//     obj_cons.end();

//     IloExpr objExpr_upper(env);
//     objExpr_upper += (x)[var_idx];    // objective is always the last variable in our construction
//     obj.setExpr(objExpr_upper);
//     objExpr_upper.end();
//     obj.setSense(IloObjective::Maximize);
//     cplex.setOut(env.getNullStream());
//     cplex.exportModel("/Users/jyang872/Desktop/CrappySolver/test.lp"); // please delete

//     cplex.solve();
//     double tolerance=1e-2;
//     if (cplex.getStatus() == IloAlgorithm::Optimal) {
//         double upper_candidate = cplex.getObjValue()+tolerance;
//         if (var_idx < node->first_stage_IX.size()) {
//             if (upper_candidate >= node->first_stage_IX[var_idx].l()){
//                 node->first_stage_IX[var_idx].u() = std::min(node->first_stage_IX[var_idx].u(), upper_candidate+tolerance);
//             } else { // this means either bug or degenerate bound
//                 if (std::abs(upper_candidate - node->first_stage_IX[var_idx].l()) < tolerance){ // correct for numerical issue
//                     node->first_stage_IX[var_idx].u() = node->first_stage_IX[var_idx].l();
//                 } else {
//                     throw std::runtime_error("Error: OBBT made the node invalid, this should not happen");
//                 }
//             }
//             if (node_is_valid && !this->validitycheck(node)){
//                 throw std::runtime_error("Error: OBBT made the node invalid, this should not happen");
//             }
//         }else{
//             if (upper_candidate >= node->second_stage_IX[var_idx - node->first_stage_IX.size()].l()){
//                 node->second_stage_IX[var_idx - node->first_stage_IX.size()].u() = std::min(node->second_stage_IX[var_idx - node->first_stage_IX.size()].u(), upper_candidate+tolerance);
//             } else { // this means either bug or degenerate bound
//                 if (std::abs(upper_candidate - node->second_stage_IX[var_idx - node->first_stage_IX.size()].l()) < tolerance){ // correct for numerical issue
//                     node->second_stage_IX[var_idx - node->first_stage_IX.size()].u() = node->second_stage_IX[var_idx - node->first_stage_IX.size()].l();
//                 } else {
//                     throw std::runtime_error("Error: OBBT made the node invalid, this should not happen");
//                 }
//             }
//             if (node_is_valid && !this->validitycheck(node)){
//                 throw std::runtime_error("Error: OBBT made the node invalid, this should not happen");
//             }
//         }
//     } else {
//         node->LBD = INFINITY; // if the lower bound is greater than the upper bound, then the node is infeasible
//         env.end();
//         return false;
//     }
//     env.end();
//     return true;
// }

bool insideAlgo::getOBBTbounds_upper(xBBNode* node, int var_idx){
    xBBNode node_copy = *node; // make a copy of the node to avoid modifying the original node in case of infeasibility
    bool node_is_valid = this->validitycheck(node);
    this->model->scenario_name = node->scenario_name;
    this->model->first_stage_IX = node->first_stage_IX;
    this->model->second_stage_IX = node->second_stage_IX;
    this->model->clearDAG(); // remove the previous DAG to avoid interference
    if (!this->solvefullModel){
        this->model->buildDAG();
    }else{
        this->model->buildFullModelDAG();
    }

    try {
        GRBEnv env = GRBEnv(true);
        env.set(GRB_IntParam_OutputFlag, 1); // suppress solver output
        env.start();
        GRBModel grbmodel(env);

        std::vector<GRBVar> x;
        this->model->generateLP(&env, &grbmodel, &x); // builds vars/constraints and sets a MINIMIZE objective on x.back()

        // --- solver parameters ---
        grbmodel.set(GRB_DoubleParam_OptimalityTol, 1e-6);   // Simplex::Tolerances::Optimality
        grbmodel.set(GRB_DoubleParam_FeasibilityTol, 1e-4);  // Simplex::Tolerances::Feasibility
        grbmodel.set(GRB_IntParam_ScaleFlag, 3);              // Read::Scale (approximate)
        grbmodel.set(GRB_IntParam_Aggregate, 0);              // AggInd = false
        grbmodel.set(GRB_IntParam_NumericFocus, 3);           // ~ IloCplex::AggInd = false (no presolve)


        // objective cutoff constraint: obj <= UBD*1.01
        // (generateLP already put the "objective variable" at x.back())
        GRBLinExpr obj_cons = x.back();
        grbmodel.addConstr(obj_cons <= node->UBD * 1.01, "obj_cutoff");

        // OBBT objective: maximize x[var_idx] (overrides the MINIMIZE objective generateLP set)
        GRBLinExpr objExpr_upper = x[var_idx];
        grbmodel.setObjective(objExpr_upper, GRB_MAXIMIZE);

        grbmodel.update(); // push the new constraint + objective before solving
        grbmodel.write("/Users/jyang872/Desktop/CrappySolver/test.lp"); // please delete

        grbmodel.optimize();

        double tolerance = 1e-2;
        int status = grbmodel.get(GRB_IntAttr_Status);
        if (status == GRB_OPTIMAL) {
            double upper_candidate = grbmodel.get(GRB_DoubleAttr_ObjVal) + tolerance;
            if (var_idx < (int)node->first_stage_IX.size()) {
                if (upper_candidate >= node->first_stage_IX[var_idx].l()){
                    node->first_stage_IX[var_idx].u() = std::min(node->first_stage_IX[var_idx].u(), upper_candidate+tolerance);
                } else { // this means either bug or degenerate bound
                    if (std::abs(upper_candidate - node->first_stage_IX[var_idx].l()) < tolerance){ // correct for numerical issue
                        node->first_stage_IX[var_idx].u() = node->first_stage_IX[var_idx].l();
                    } else {
                        throw std::runtime_error("Error: OBBT made the node invalid, this should not happen");
                    }
                }
                // if (node_is_valid && !this->validitycheck(node)){
                //     throw std::runtime_error("Error: OBBT made the node invalid, this should not happen");
                // }
            } else {
                if (upper_candidate >= node->second_stage_IX[var_idx - node->first_stage_IX.size()].l()){
                    node->second_stage_IX[var_idx - node->first_stage_IX.size()].u() = std::min(node->second_stage_IX[var_idx - node->first_stage_IX.size()].u(), upper_candidate+tolerance);
                } else { // this means either bug or degenerate bound
                    if (std::abs(upper_candidate - node->second_stage_IX[var_idx - node->first_stage_IX.size()].l()) < tolerance){ // correct for numerical issue
                        node->second_stage_IX[var_idx - node->first_stage_IX.size()].u() = node->second_stage_IX[var_idx - node->first_stage_IX.size()].l();
                    } else {
                        throw std::runtime_error("Error: OBBT made the node invalid, this should not happen");
                    }
                }
                // if (node_is_valid && !this->validitycheck(node)){
                //     throw std::runtime_error("Error: OBBT made the node invalid, this should not happen");
                // }
            }
        } else {
            node->LBD = INFINITY; // if the lower bound is greater than the upper bound, then the node is infeasible
            return false;
        }
        return true;

    } catch (GRBException& e) {
        std::cerr << "Gurobi error code = " << e.getErrorCode() << ": " << e.getMessage() << std::endl;
        throw;
    }
}
bool insideAlgo::getOBBTbounds_lower(xBBNode* node, int var_idx){
    xBBNode node_copy = *node; // make a copy of the node to avoid modifying the original node in case of infeasibility
    bool node_is_valid = this->validitycheck(node);
    this->model->scenario_name = node->scenario_name;
    this->model->first_stage_IX = node->first_stage_IX;
    this->model->second_stage_IX = node->second_stage_IX;
    this->model->clearDAG(); // remove the previous DAG to avoid interference
    if (!this->solvefullModel){
        this->model->buildDAG();
    }else{
        this->model->buildFullModelDAG();
    }

    try {
        GRBEnv env = GRBEnv(true);
        env.set(GRB_IntParam_OutputFlag, 1); // suppress solver output
        env.start();
        GRBModel grbmodel(env);

        std::vector<GRBVar> x;
        this->model->generateLP(&env, &grbmodel, &x); // builds vars/constraints and sets a MINIMIZE objective on x.back()

        // --- solver parameters ---
        grbmodel.set(GRB_DoubleParam_OptimalityTol, 1e-6);   // Simplex::Tolerances::Optimality
        grbmodel.set(GRB_DoubleParam_FeasibilityTol, 1e-4);  // Simplex::Tolerances::Feasibility
        grbmodel.set(GRB_IntParam_ScaleFlag, 3);              // Read::Scale (approximate)
        grbmodel.set(GRB_IntParam_Aggregate, 0);              // AggInd = false
        grbmodel.set(GRB_IntParam_NumericFocus, 3);           // ~ IloCplex::AggInd = false (no presolve)

        // objective cutoff constraint: obj <= UBD*1.01
        GRBLinExpr obj_cons = x.back();
        grbmodel.addConstr(obj_cons <= node->UBD * 1.01, "obj_cutoff");

        // OBBT objective: minimize x[var_idx] (overrides the MINIMIZE objective generateLP already set,
        // but on a different variable — x[var_idx] instead of x.back())
        GRBLinExpr objExpr_lower = x[var_idx];
        grbmodel.setObjective(objExpr_lower, GRB_MINIMIZE);

        grbmodel.update(); // push the new constraint + objective before solving
        grbmodel.write("/Users/jyang872/Desktop/CrappySolver/test.lp"); // please delete

        grbmodel.optimize();

        double tolerance = 1e-2;
        int status = grbmodel.get(GRB_IntAttr_Status);
        if (status == GRB_OPTIMAL) {
            double lower_candidate = grbmodel.get(GRB_DoubleAttr_ObjVal) - tolerance; // subtract tolerance to avoid numerical issue
            if (var_idx < (int)node->first_stage_IX.size()) {
                if (lower_candidate <= node->first_stage_IX[var_idx].u()){
                    node->first_stage_IX[var_idx].l() = std::max(node->first_stage_IX[var_idx].l(), lower_candidate-tolerance);
                } else { // this means either bug or degenerate bound
                    if (std::abs(lower_candidate - node->first_stage_IX[var_idx].u()) < tolerance){ // correct for numerical issue
                        node->first_stage_IX[var_idx].l() = node->first_stage_IX[var_idx].u();
                    } else {
                        throw std::runtime_error("Error: OBBT made the node invalid, this should not happen");
                    }
                }
                // if (node_is_valid && !this->validitycheck(node)){
                //     throw std::runtime_error("Error: OBBT made the node invalid, this should not happen");
                // }
            } else {
                if (lower_candidate <= node->second_stage_IX[var_idx - node->first_stage_IX.size()].u()){
                    node->second_stage_IX[var_idx - node->first_stage_IX.size()].l() = std::max(node->second_stage_IX[var_idx - node->first_stage_IX.size()].l(), lower_candidate-tolerance);
                } else { // this means either bug or degenerate bound
                    if (std::abs(lower_candidate - node->second_stage_IX[var_idx - node->first_stage_IX.size()].u()) < tolerance){ // correct for numerical issue
                        node->second_stage_IX[var_idx - node->first_stage_IX.size()].l() = node->second_stage_IX[var_idx - node->first_stage_IX.size()].u();
                    } else {
                        throw std::runtime_error("Error: OBBT made the node invalid, this should not happen");
                    }
                }
                // if (node_is_valid && !this->validitycheck(node)){
                //     throw std::runtime_error("Error: OBBT made the node invalid, this should not happen");
                // }
            }
        } else {
            node->LBD = INFINITY; // if the lower bound is greater than the upper bound, then the node is infeasible
            return false;
        }
        return true;

    } catch (GRBException& e) {
        std::cerr << "Gurobi error code = " << e.getErrorCode() << ": " << e.getMessage() << std::endl;
        throw;
    }
}





bool insideAlgo::validitycheck(xBBNode* node){
    if (node->UBD_solution.size()>node->first_stage_IX.size()+node->second_stage_IX.size()){
        throw std::runtime_error("Node is invalid, UBD_solution size is greater than the number of variables. UBD_solution size: " + std::to_string(node->UBD_solution.size()) + ", number of variables: " + std::to_string(node->first_stage_IX.size() + node->second_stage_IX.size()));

    }
    double tolerance = 1e-4; // set a small tolerance for numerical issues
    for (int i = 0; i < node->first_stage_IX.size(); i++) {
        if (node->UBD_solution[i] >= node->first_stage_IX[i].l()-tolerance && node->UBD_solution[i] <= node->first_stage_IX[i].u()+tolerance) {
            continue;
        }else{
            //std::cout<<"Node is invalid, UBD_solution["<<i<<"] = "<<node->UBD_solution[i]<<" is not within the bounds of first_stage_IX["<<i<<"] = ("<<node->first_stage_IX[i].l()<<","<<node->first_stage_IX[i].u()<<")"<<std::endl;
            return false;
        }
    }
    for (int i = 0; i < node->second_stage_IX.size(); i++) {
        if (node->UBD_solution[i+node->first_stage_IX.size()] >= node->second_stage_IX[i].l()-tolerance && node->UBD_solution[i+node->first_stage_IX.size()] <= node->second_stage_IX[i].u()+tolerance) {
            continue;
        }else{
            //std::cout<<"Node is invalid, UBD_solution["<<i+node->first_stage_IX.size()<<"] = "<<node->UBD_solution[i+node->first_stage_IX.size()]<<" is not within the bounds of second_stage_IX["<<i<<"] = ("<<node->second_stage_IX[i].l()<<","<<node->second_stage_IX[i].u()<<")"<<std::endl;
            return false;
        }
    }
    // if we reach here, then the node is valid
    return true;

}
void insideAlgo::printLBDsolution(xBBNode* node){
    for (int i = 0; i < node->first_stage_IX.size()+node->second_stage_IX.size(); i++) {
        std::cout<<"Variable "<<i<<": "<<node->branchheuristic.LBD_opt_pt[i]<<std::endl;
    }
}
#endif