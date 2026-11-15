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

#include "3rdParty/cadical/src/cadical.hpp"
#include "WrapperSatSolver.hpp"

namespace discount {
class WrapperSatSolverCadical : public WrapperSatSolver {
 private:
  CaDiCaL::Solver *m_solver;

 public:
  /**
   * @brief Construct a new CaDiCaL solver.
   *
   */
  WrapperSatSolverCadical();

  /**
   * @brief Destroy the object.
   */
  ~WrapperSatSolverCadical();

  /**
   * @brief Initializes the CNF formula in the SAT solver CaDiCaL.
   *
   * This function sets up the solver with the provided number of Boolean
   * variables and the set of clauses representing the CNF (Conjunctive Normal
   * Form) formula.
   *
   * @param nbVar The number of Boolean variables.
   * @param clauses The set of clauses that define the CNF formula.
   */
  void setCnf(unsigned nbVar, const std::vector<std::vector<Lit>> &clauses);

  /**
   * @brief Invokes the SAT solver CaDiCaL with a given list of assumptions.
   *
   * This function passes a list of literals to the SAT solver, assuming them to
   * be true, and determines if the problem is satisfiable under these
   * conditions.
   *
   * @param assums The list of literals assumed to be true.
   * @return True if the problem is satisfiable, false otherwise.
   */
  bool solve(const std::vector<Lit> &assums);
};

}  // namespace discount