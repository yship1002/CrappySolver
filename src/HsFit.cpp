#include "src/HsFit.h"
#include "ilcplex/ilocplex.h"
#include <algorithm>
#include <chrono>
#include <iostream>

HsFit::HsFit(const std::vector<mc::Interval>& root_box, int num_scenarios, double sigma_)
    : S(num_scenarios), n(static_cast<int>(root_box.size())), sigma(sigma_) {
    for (const auto& iv : root_box){
        lower.push_back(iv.l());
        width.push_back(iv.u()>iv.l() ? iv.u()-iv.l() : 1.0);
    }
}

HsTerm HsFit::term(const Theta& theta, int s) const {
    HsTerm t;
    if (std::all_of(theta.w.begin(),theta.w.end(),[](double v){ return v==0.0; })) return t; // zero weights: no term
    t.slope.assign(n,0.0);
    for (int i=0;i<n;i++){
        double mean=0.0;
        for (int r=0;r<S;r++) mean+=theta.w[r*n+i]/S;
        t.slope[i]=sigma*(mean-theta.w[s*n+i])/width[i];
        t.constant-=t.slope[i]*lower[i];
    }
    return t;
}

void HsFit::addPoint(const HsTerm& term, int s, const std::vector<double>& x, double ubd){
    if (static_cast<int>(x.size())<n) return;
    HsPoint pt;
    pt.scenario=s;
    pt.y.assign(x.begin(),x.begin()+n);
    pt.f=ubd-(term.empty()?0.0:term.value(pt.y));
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
        for (double w : centre.w) th.add(IloNumVar(env, std::max(-theta_max,w-delta), std::min(theta_max,w+delta)));
        for (int s=0;s<S;s++) tau.add(IloNumVar(env,-IloInfinity,IloInfinity));
        IloModel model(env);
        IloRangeArray rows(env);
        // tau_s + h_s(y_k) - mean_t h_t(y_k) <= f_k
        for (const HsPoint* pt : inside){
            IloExpr lhs(env);
            lhs+=tau[pt->scenario];
            for (int i=0;i<n;i++){
                const double u=(pt->y[i]-lower[i])/width[i];
                for (int r=0;r<S;r++){
                    const double share=(r==pt->scenario?1.0:0.0)-1.0/S;
                    lhs+=share*u*th[r*n+i];
                }
            }
            rows.add(lhs<=pt->f/sigma); // LP is in units of sigma
            lhs.end();
        }
        model.add(th);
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
            for (size_t j=0;j<result.w.size();j++) result.w[j]=vals[j];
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

void HsFit::savePool(std::ostream& out) const{
    out<<pool.size()<<"\n";
    for (const auto& p : pool){
        out<<p.scenario<<" "<<p.f<<" "<<p.y.size();
        for (double v : p.y) out<<" "<<v;
        out<<"\n";
    }
}
bool HsFit::loadPool(std::istream& in){
    size_t count=0;
    if (!(in>>count)) return false;
    pool.assign(count,HsPoint{});
    for (auto& p : pool){
        size_t m=0;
        if (!(in>>p.scenario>>p.f>>m)) return false;
        p.y.assign(m,0.0);
        for (double& v : p.y) in>>v;
    }
    return static_cast<bool>(in);
}
