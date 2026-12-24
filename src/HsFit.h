#ifndef HSFIT_H
#define HSFIT_H
#include <mcpp/include/interval.hpp>
#include <iostream>
#include <vector>

/**
 * Data-driven h_s: scenario s solves  min cost_s + d_s(y),  d_s = mean_t h_t - h_s,
 *   h_s(y) = sigma * sum_i a_si u_i,   u = first stage y scaled to [0,1] on the ROOT box.
 * The d_s sum to zero for every y and every weight, so the sum of the scenario lower bounds is a
 * valid node bound for ANY weights. The weights are fitted by a small LP (CPLEX) over the points in the pool.
 */
struct HsTerm { // d_s(y) = constant + sum_i slope[i] * y_i
    std::vector<double> slope;
    double constant=0.0;
    bool empty() const { return slope.empty(); }
    double value(const std::vector<double>& y) const {
        double total=constant;
        for (size_t i=0;i<slope.size();i++) total+=slope[i]*y[i];
        return total;
    }
};
struct HsPoint { // one solved scenario: its own cost f (without d_s) at the first stage point y
    int scenario;
    std::vector<double> y;
    double f;
};
class HsFit {
    public:
        struct Theta {
            std::vector<double> w; // w[s*n+i] = a_si
        };
        HsFit()=default;
        HsFit(const std::vector<mc::Interval>& root_box, int num_scenarios, double sigma);
        Theta zero() const { return Theta{std::vector<double>(static_cast<size_t>(S)*n, 0.0)}; }
        HsTerm term(const Theta& theta, int s) const;
        // x: all variables (first stage first) of a feasible point of scenario s; ubd: its value INCLUDING d_s
        void addPoint(const HsTerm& term, int s, const std::vector<double>& x, double ubd);
        /** max sum_s tau_s  s.t. tau_s <= f_k + d_s(y_k; w) for every pool point in box, |w-centre.w| <= delta.
         *  Returns false (result = centre) if a scenario has no point in the box or the LP fails.
         *  predicted is the LP optimum (an optimistic guess, NOT a bound); seconds is the CPLEX solve time. */
        bool refit(const Theta& centre, double delta, const std::vector<mc::Interval>& box,
                   Theta& result, double& predicted, double& seconds) const;
        size_t poolSize() const { return pool.size(); }
        void savePool(std::ostream& out) const; // for the root checkpoint; caller sets the precision
        bool loadPool(std::istream& in);
        double theta_max=20.0;
    private:
        int S=0, n=0;
        double sigma=1.0;
        std::vector<double> lower, width;
        std::vector<HsPoint> pool;
};
#endif // HSFIT_H
