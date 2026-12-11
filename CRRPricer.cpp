#include "CRRPricer.h"
#include <cmath>
#include <stdexcept>

CRRPricer::CRRPricer(Option* option, int depth, double asset_price,
                     double up, double down, double interest_rate) {
    if (option->isAsianOption())
        throw std::invalid_argument("CRRPricer : pas d'option asiatique");

    if (!(down < interest_rate && interest_rate < up))
        throw std::invalid_argument("Arbitrage : il faut D < R < U");

    _option = option;
    _depth = depth;
    _assetPrice = asset_price;
    _up = up;
    _down = down;
    _interestRate = interest_rate;
    _computed = false;

    _tree.setDepth(depth);
    _exercise.setDepth(depth);
}

// Approximation de Black-Scholes : h = T/N
CRRPricer::CRRPricer(Option* option, int depth, double asset_price,
                     double r, double volatility) {
    if (option->isAsianOption())
        throw std::invalid_argument("CRRPricer : pas d'option asiatique");

    double h = option->getExpiry() / depth;

    _option = option;
    _depth = depth;
    _assetPrice = asset_price;
    _up = std::exp((r + 0.5 * volatility * volatility) * h + volatility * std::sqrt(h)) - 1;
    _down = std::exp((r + 0.5 * volatility * volatility) * h - volatility * std::sqrt(h)) - 1;
    _interestRate = std::exp(r * h) - 1;
    _computed = false;

    _tree.setDepth(depth);
    _exercise.setDepth(depth);
}

void CRRPricer::compute() {
    double q = (_interestRate - _down) / (_up - _down);
    double ratio = (1 + _up) / (1 + _down);

    // S(N,0) = S0 * (1+D)^N
    double S0n = _assetPrice;
    for (int k = 0; k < _depth; k++)
        S0n = S0n * (1 + _down);

    // A maturite : H(N,i) = h(S(N,i))
    double S = S0n;
    for (int i = 0; i <= _depth; i++) {
        double payoff = _option->payoff(S);
        _tree.setNode(_depth, i, payoff);
        _exercise.setNode(_depth, i, _option->isAmericanOption() && payoff > 0);
        S = S * ratio;
    }

    // Recurrence en remontant l'arbre
    for (int n = _depth - 1; n >= 0; n--) {
        S0n = S0n / (1 + _down);   // S(n,0) = S0 * (1+D)^n
        S = S0n;
        for (int i = 0; i <= n; i++) {
            double continuation = (q * _tree.getNode(n + 1, i + 1)
                                 + (1 - q) * _tree.getNode(n + 1, i)) / (1 + _interestRate);

            if (_option->isAmericanOption()) {
                double intrinsic = _option->payoff(S);
                if (intrinsic >= continuation) {
                    _tree.setNode(n, i, intrinsic);
                    _exercise.setNode(n, i, true);
                } else {
                    _tree.setNode(n, i, continuation);
                    _exercise.setNode(n, i, false);
                }
            } else {
                _tree.setNode(n, i, continuation);
                _exercise.setNode(n, i, false);
            }
            S = S * ratio;
        }
    }
    _computed = true;
}

double CRRPricer::get(int n, int i) {
    if (!_computed)
        compute();
    return _tree.getNode(n, i);
}

bool CRRPricer::getExercise(int n, int i) {
    if (!_computed)
        compute();
    return _exercise.getNode(n, i);
}

double CRRPricer::operator()(bool closed_form) {
    // La formule fermee ne vaut que pour les options europeennes
    if (closed_form && !_option->isAmericanOption()) {
        double q = (_interestRate - _down) / (_up - _down);

        // S(N,0) = S0 * (1+D)^N  et  (1+R)^N
        double S = _assetPrice;
        double discount = 1;
        for (int k = 0; k < _depth; k++) {
            S = S * (1 + _down);
            discount = discount * (1 + _interestRate);
        }

        double sum = 0;
        for (int i = 0; i <= _depth; i++) {
            double logC = std::lgamma(_depth + 1) - std::lgamma(i + 1) - std::lgamma(_depth - i + 1);
            double proba = std::exp(logC + i * std::log(q) + (_depth - i) * std::log(1 - q));
            sum += proba * _option->payoff(S);
            S = S * (1 + _up) / (1 + _down);
        }
        return sum / discount;
    }

    if (!_computed)
        compute();
    return _tree.getNode(0, 0);
}
