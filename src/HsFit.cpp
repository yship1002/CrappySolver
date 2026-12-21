#include "src/HsFit.h"
#include "ilcplex/ilocplex.h"
#include <algorithm>
#include <chrono>
#include <iostream>

double HsTerm::value(const std::vector<double>& y) const {
    double total=0.0;
    for (size_t i=0;i<B.size();i++){
        const double u=(y[i]-lower[i])/width[i];
        total+=B[i]*u+G[i]*u*u;
    }
    return total;
}

HsFit::HsFit(const std::vector<mc::Interval>& root_box, int num_scenarios, double sigma_)
    : S(num_scenarios), n(static_cast<int>(root_box.size())), sigma(sigma_) {
    for (const auto& iv : root_box){
        lower.push_back(iv.l());
        width.push_back(iv.u()>iv.l() ? iv.u()-iv.l() : 1.0);
    }
}

HsTerm HsFit::term(const Theta& theta, int s) const {
    HsTerm t;
    t.lower=lower;
    t.width=width;
    t.B.assign(n,0.0);
    t.G.assign(n,0.0);
    for (int p=0;p<2*n;p++){
        double mean=0.0;
        for (int r=0;r<S;r++) mean+=theta[r*2*n+p];
        mean/=S;
        const double coeff=sigma*(mean-theta[s*2*n+p]);
        (p<n ? t.B[p] : t.G[p-n])=coeff;
    }
    return t;
}

void HsFit::addPoint(const HsTerm& term, int s, const std::vector<double>& x, double ubd){
    if (static_cast<int>(x.size())<n) return;
    HsPoint pt;
    pt.scenario=s;
    pt.y.assign(x.begin(),x.begin()+n);
    pt.f=ubd-term.value(pt.y);
    pool.push_back(std::move(pt));
}

bool HsFit::refit(const Theta& centre, double delta, const std::vector<mc::Interval>& box,
                  Theta& result, double& predicted, double& seconds) const {
    result=centre;
    predicted=0.0;
    seconds=0.0;
    std::vector<const HsPoint*> inside;
    std::vector<char> covered(S,0);
    for (const auto& pt : pool){
        bool in=true;
        for (int i=0;i<n && in;i++) in=pt.y[i]>=box[i].l()-2e-4 && pt.y[i]<=box[i].u()+2e-4; // Gurobi points may violate bounds by its FeasibilityTol (1e-4)
        if (in){
            inside.push_back(&pt);
            covered[pt.scenario]=1;
        }
    }
    if (std::count(covered.begin(),covered.end(),1)<S){
        std::cout<<"HsFit: a scenario has no stored point in this box, theta unchanged"<<std::endl;
        return false;
    }

    IloEnv env;
    bool ok=false;
    try{
        IloNumVarArray th(env), tau(env);
        for (size_t j=0;j<centre.size();j++){
            th.add(IloNumVar(env, std::max(-theta_max,centre[j]-delta), std::min(theta_max,centre[j]+delta)));
        }
        for (int s=0;s<S;s++) tau.add(IloNumVar(env,-IloInfinity,IloInfinity));
        IloModel model(env);
        IloRangeArray rows(env);
        // sum_s theta_s = 0 makes mean_t h_t vanish, so d_s = -h_s and each row only holds scenario s's own weights
        for (const HsPoint* pt : inside){
            IloExpr lhs(env);
            lhs+=tau[pt->scenario];
            for (int i=0;i<n;i++){
                const double u=(pt->y[i]-lower[i])/width[i];
                lhs+=u*th[pt->scenario*2*n+i];
                lhs+=u*u*th[pt->scenario*2*n+n+i];
            }
            rows.add(lhs<=pt->f/sigma); // LP is in units of sigma
            lhs.end();
        }
        for (int p=0;p<2*n;p++){
            IloExpr sum(env);
            for (int s=0;s<S;s++) sum+=th[s*2*n+p];
            rows.add(sum==0.0);
            sum.end();
        }
        model.add(rows);
        model.add(IloMaximize(env,IloSum(tau)));

        IloCplex cplex(model);
        cplex.setOut(env.getNullStream());
        cplex.setWarning(env.getNullStream());
        cplex.setParam(IloCplex::Param::ClockType, 2);
        auto start=std::chrono::high_resolution_clock::now();
        cplex.solve();
        std::chrono::duration<double> elapsed=std::chrono::high_resolution_clock::now()-start;
        seconds=elapsed.count();
        if (cplex.getStatus()==IloAlgorithm::Optimal){
            IloNumArray vals(env);
            cplex.getValues(vals,th);
            for (size_t j=0;j<result.size();j++) result[j]=vals[j];
            predicted=sigma*cplex.getObjValue();
            ok=true;
        }else{
            std::cout<<"HsFit: LP status "<<cplex.getStatus()<<", theta unchanged"<<std::endl;
        }
    }catch (IloException& e){
        std::cerr<<"HsFit: CPLEX exception: "<<e<<std::endl;
    }
    env.end();
    return ok;
}
