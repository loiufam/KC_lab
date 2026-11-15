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

#include "Agent.hpp"
#include "src/formula/Formula.hpp"
#include "src/formula/WeightedCNF.hpp"

namespace discount {

class Master : public Agent {
 private:
  Formula *m_formula;
  int m_worldSize;

 public:
  /**
   * @brief Initializes the master with its MPI rank and the path to the
   * instance to be solved.
   *
   * This function sets up the master process by assigning its MPI rank and
   * specifying the file path of the problem instance to solve.
   *
   * @param id The MPI rank of the master process.
   * @param name The file path of the instance to be solved.
   * @param worldSize The MPI world size.
   */
  Master(int id, Formula *formula, int worldSize);

  /**
   * @brief Broadcasts a weighted CNF  formula to all agents.
   *
   * This function distributes a weighted CNF formula to all participating
   * agents in the MPI_COMM_WORLD.
   *
   * @param wcnf is the weighted CNF formula to be broadcast.
   */
  void bcWCNF(Formula *formula);

  /**
   * @brief Executes the main routine of the master process.
   *
   * This function contains the core logic for running the master process.
   *
   * @param option is the list of options.
   */
  void run(const Option &option);

  /**
   * @brief Computes the number of models for a given formula.
   *
   * This function calculates the total number of models (satisfying
   * assignments) of a formula, potentially utilizing a list of cubes to
   * partition the search space for parallel or distributed computation.
   *
   * @tparam T The numeric type used for counting, such as `mpz::mpf_float` or
   * `mpz_int`.
   *
   * @param[in] formula The formula whose models are to be counted.
   * @param[in] cubes A list of cubes, where each cube represents a subset of
   * the search space, allowing work to be distributed among workers.
   */
  template <typename T>
  void modelCounter(Formula *formula, std::vector<std::vector<Lit>> &cubes);
};
}  // namespace discount