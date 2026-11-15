/*
 * discount
 * Copyright (C) 2024  Univ. Artois & CNRS
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public License
 * along with this library; if not, write to the Free Software Foundation,
 * Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301 USA
 */

#pragma once

#include "3rdParty/sharpsat-td/src/solver.h"
#include "WrapperCounter.hpp"

namespace discount {

// K for sstd
template <class T>
class WrapperCounteSharpSatTD : public WrapperCounter {
 private:
  sstd::Solver<T>* m_counter;  // sharpSAT solver
  T m_storeCount;

  FormulaTypeEnum m_typeFormula;

  /**
   * @brief Resolves the type of the counter and safely deletes it.
   *
   * This function checks the type of the formula and deletes the associated
   * counter object based on its resolved type. If the counter is not
   * initialized, the function exits without performing any operation.
   */
  inline void deleteCounter() {
    if (!m_counter) return;
    delete m_counter;

    m_storeCount = T::Zero();
  }  // deleteCounter

 public:
  /**
   * @brief Constructor.
   */
  WrapperCounteSharpSatTD() {
    m_counter = NULL;
    m_storeCount = T::Zero();
    m_typeFormula = MP_NONE;
  }  // constructor

  /**
   * @brief Destructor.
   */
  ~WrapperCounteSharpSatTD() { deleteCounter(); }  // destructor

  /**
   * @brief Initializes the counter using the specified formula and options.
   *
   * This function sets up the counter with a given CNF formula and
   * configuration options.
   *
   * @param formula The CNF formula to be used for initialization.
   * @param option The configuration options for the counter.
   */
  void initCounter(Formula* formula, const OptionCounter& optionCounter) {
    deleteCounter();
    m_typeFormula = formula->getType();

    std::vector<mpz::mpf_float> weightLit;
    std::vector<mpz::mpf_float> weightVar;
    unsigned nbVar = formula->getNbVar();  // number of vars

    // TODO: Not handle projected Vars
    // std::vector<Var> selected = formula->getProjectedVar();

    // collect infomations

    std::vector<std::vector<int> > clauses;
    for (auto& cl : formula->getClauses()) {
      std::vector<int> clause;
      for (auto& l : cl) {
        clause.push_back(l.human());
      }
      clauses.push_back(clause);
    }

    formula->getWeightsInFloat(weightLit, weightVar);
    assert(weightLit.size() == weightVar.size());
    assert(weightLit.size() == nbVar * 2 + 2);

    bool allOne = true;
    std::vector<std::string> litWeights(nbVar * 2 + 2, "");
    for (unsigned var = 1; var <= nbVar; var++) {
      if (weightLit[var << 1] != 1 || weightLit[var << 1 | 1] != 1)
        allOne = false;
      litWeights[var << 1] = weightLit[var << 1].str();
      litWeights[var << 1 | 1] = weightLit[var << 1 | 1].str();
    }

    std::vector<double> partialOrder = optionCounter.getPartialOrder();
    // double scaleFactor = optionCounter.getScaleFactor();

    if (partialOrder.empty()) {
      std::cout << "c [WRAPPER COUNTER SHARPSAT-TD]: Heuristic without "
                   "partialOrder Score (Tree-Decomposition Except)"
                << std::endl;
    } else if (optionCounter.verbosity) {
      std::cout << "c [WRAPPER COUNTER SHARPSAT-TD]: Heuristic with "
                   "partialOrder Score (Tree-Decomposition Except)"
                << std::endl;
    }

    // create a SharpSat-TD counter with the default configuration.
    sstd::SolverConfiguration config;
    std::mt19937_64 gen(1337);  // Random only used in component hash

    m_counter = new sstd::Solver<T>(gen);

    m_counter->config() = config;
    {                              // config solver
      uint64_t cacheInMB = 32000;  // 32G default
      uint64_t cacheSize =
          (cacheInMB / 2 - 500) * (uint64_t)1000000;  // calc by SharpSAT-TD
      m_counter->statistics().maximum_cache_size_bytes_ = cacheSize;
    }

    m_counter->prepareSolver(nbVar, clauses.size(), clauses);
    m_counter->prepareTWScoreWithOrder(partialOrder);
    if (!allOne) m_counter->prepareLitWeights(litWeights, nbVar);

  }  // initCounter

  /**
   * @brief Counts the number of models for the underlying formula with applied
   * assumptions.
   *
   * This function computes the number of satisfying assignments (models) for
   * the formula after conditioning it with the provided assumption literals.
   *
   * @param[in] assums A vector of literals representing the assumptions to be
   * applied to the formula.
   * @return The number of models as a string.
   */
  std::string count(const std::vector<Lit>& assums) {
    std::vector<int> assumption;
    assumption.reserve(assums.size());
    for (auto& l : assums) assumption.push_back(l.human());

    T count = m_counter->solveWithCube(assumption);
    return count.str();
  }  // count

  /**
   * @brief Counts the number of models for the underlying formula with applied
   * assumptions and accumulates the result.
   *
   * This function calculates the number of satisfying assignments (models) for
   * the formula after conditioning it with the given assumption literals.
   * Instead of returning the result directly, the function stores the computed
   * count in an internal variable, allowing the result to be retrieved later.
   *
   * @param[in] assums A vector of literals representing the assumptions to be
   * applied to the formula.
   */
  void countAndAccumulate(const std::vector<Lit>& assums) {
    std::vector<int> assumption;
    assumption.reserve(assums.size());
    for (auto& l : assums) assumption.push_back(l.human());

    m_storeCount += m_counter->solveWithCube(assumption);
  }  // countAndAccumulate

  /**
   * @brief Retrieves the stored count of models.
   *
   * This function returns the accumulated count of models computed during
   * previous operations. The result is typically stored as a string.
   *
   * @return A string representing the stored count of models.
   */
  inline std::string getStoreCount() {
    return m_storeCount.str();
  }  // getStoreCount

  /**
   * @brief Resets the stored count of models.
   *
   * This function clears the accumulated count of models, resetting the
   * internal storage to 0.
   */
  inline void resetStoreCount() {
    m_storeCount = T::Zero();
  }  // restetStoreCount
};
}  // namespace discount