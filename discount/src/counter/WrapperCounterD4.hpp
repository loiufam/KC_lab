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

#include "3rdParty/d4/src/configurations/Configuration.hpp"
#include "3rdParty/d4/src/methods/Counter.hpp"
#include "3rdParty/d4/src/methods/MethodManager.hpp"
#include "3rdParty/d4/src/options/preprocs/OptionPreprocManager.hpp"
#include "3rdParty/d4/src/preprocs/PreprocManager.hpp"
#include "3rdParty/d4/src/problem/cnf/ProblemManagerCnf.hpp"
#include "WrapperCounter.hpp"

namespace discount {
template <class T>
class WrapperCounterD4 : public WrapperCounter {
 private:
  d4::DpllStyleMethod<T, T> *m_counter;
  T m_storeCount;

  FormulaTypeEnum m_typeFormula;
  std::vector<d4::Var> m_variables;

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

    m_storeCount = 0;
  }  // deleteCounter

 public:
  /**
   * @brief Constructor.
   */
  WrapperCounterD4() {
    m_counter = NULL;
    m_storeCount = 0;
    m_typeFormula = MP_NONE;
  }  // constructor

  /**
   * @brief Destructor.
   */
  ~WrapperCounterD4() { deleteCounter(); }  // destructor

  /**
   * @brief Initializes the counter using the specified formula and options.
   *
   * This function sets up the counter with a given CNF formula and
   * configuration options.
   *
   * @param formula The CNF formula to be used for initialization.
   * @param option The configuration options for the counter.
   */
  void initCounter(Formula *formula, const OptionCounter &optionCounter) {
    deleteCounter();
    m_typeFormula = formula->getType();

    m_variables.resize(formula->getNbVar());
    for (unsigned i = 0; i < formula->getNbVar(); i++) m_variables[i] = i + 1;

    std::vector<mpz::mpf_float> weightLit;
    std::vector<mpz::mpf_float> weightVar;
    std::vector<Var> selected = formula->getProjectedVar();

    formula->getWeightsInFloat(weightLit, weightVar);
    d4::ProblemManagerCnf *problem = new d4::ProblemManagerCnf(
        formula->getNbVar(), weightLit, weightVar, selected);

    std::vector<std::vector<d4::Lit>> &clauses = problem->getClauses();
    for (auto &cl : formula->getClauses()) {
      std::vector<d4::Lit> clause;
      for (auto &l : cl) {
        clause.push_back(d4::Lit::makeLit(l.var(), l.sign()));
      }
      clauses.push_back(clause);
    }

    // create a d4 counter with the default configuration.
    d4::OptionDpllStyleMethod options;
    options.verbosity = optionCounter.verbosity;
    options.optionSolver.solverName = d4::GLUCOSE_CNF;

    options.optionBranchingHeuristic.optionPartialOrderHeuristic.scaleFactor =
        optionCounter.getScaleFactor();
    options.optionBranchingHeuristic.optionPartialOrderHeuristic.givenOrder =
        optionCounter.getPartialOrder();

    switch (optionCounter.getPartialOrderCounter()) {
      case OptionCounter::PARTIAL_ORDER_SHARE:
        if (optionCounter.verbosity)
          std::cout << "c [WRAPPER COUNTER D4] Partial Order shared between "
                       "workers\n";
        options.optionBranchingHeuristic.optionPartialOrderHeuristic
            .partialOrderMethod = d4::PARTIAL_ORDER_GIVEN;
        break;
      case OptionCounter::PARTIAL_ORDER_COMPUTE:
        if (optionCounter.verbosity)
          std::cout << "c [WRAPPER COUNTER D4] Partial Order recomputed by "
                       "each worker\n";
        // we don't need to recompute it if it is given.
        if (optionCounter.getPartialOrder().size()) {
          std::cout << "c [WRAPPER COUNTER D4] No need to recompute!\n";
          options.optionBranchingHeuristic.optionPartialOrderHeuristic
              .partialOrderMethod = d4::PARTIAL_ORDER_GIVEN;
        } else
          options.optionBranchingHeuristic.optionPartialOrderHeuristic
              .partialOrderMethod = d4::PARTIAL_ORDER_TREE_DECOMPOSITION;
        break;
      default:
        options.optionBranchingHeuristic.optionPartialOrderHeuristic
            .partialOrderMethod = d4::PARTIAL_ORDER_NONE;
        if (optionCounter.verbosity)
          std::cout << "c [WRAPPER COUNTER D4] No partial order set\n";
        break;
    }

#if 0
    std::ofstream tmp("/dev/null");
    m_counter = new d4::DpllStyleMethod<T, T>(options, problem, tmp);
#else
    m_counter = new d4::DpllStyleMethod<T, T>(options, problem, std::cout);
#endif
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
  std::string count(const std::vector<Lit> &assums) {
    std::vector<d4::Lit> assumption;
    assumption.reserve(assums.size());
    for (auto &l : assums)
      assumption.push_back(d4::Lit::makeLit(l.var(), l.sign()));

    T count = m_counter->count(m_variables, assumption, std::cout);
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
  void countAndAccumulate(const std::vector<Lit> &assums) {
    std::vector<d4::Lit> assumption;
    assumption.reserve(assums.size());
    for (auto &l : assums)
      assumption.push_back(d4::Lit::makeLit(l.var(), l.sign()));

    m_storeCount += m_counter->count(m_variables, assumption, std::cout);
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
  inline void resetStoreCount() { m_storeCount = 0; }  // restetStoreCount
};
}  // namespace discount