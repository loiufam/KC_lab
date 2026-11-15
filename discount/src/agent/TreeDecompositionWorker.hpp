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
#include "src/option/OptionCubeGenerator.hpp"

namespace discount {
class TreeDecompositionWorker : public Agent {
 private:
  int m_idMaster;
  Formula *m_formula;

  double *m_localBestOrder;
  double *m_globalBestOrder;

 public:
  /**
   * @brief Constructs an agent for computing the tree decomposition of a given
   * CNF formula.
   *
   * @param id The unique identifier for this worker.
   * @param idMaster The identifier of the master process this worker reports
   * to.
   * @param[in] formula is the formula we want to get the tree widht.
   */
  TreeDecompositionWorker(int id, int idMaster, Formula *formula);

  /**
   * @brief Destroy the Tree Decomposition Worker object
   */
  ~TreeDecompositionWorker();

  /**
   * @brief Executes the main routine of the worker process.
   *
   * This function contains the core logic for running the worker process. It
   * computes the tree decomposition of the formula (given a partial order on
   * the variables). The method got a budget from the option parameter (i.e. the
   * option type is OptionTreeDecomposition).
   *
   * @param option is the list of options.
   */
  void run(const Option &option) override;

  /**
   * @brief Retrieves the locally computed best order.
   *
   * This function returns a pointer to the locally determined best order.
   *
   * @return A pointer to an array representing the local best order.
   */
  inline double *getLocalBestOrder() { return m_localBestOrder; }

  /**
   * @brief Retrieves the globally computed best order.
   *
   * This function returns a pointer to the globally determined best order (the
   * same share by all the worker).
   *
   * @return A pointer to an array representing the global best order.
   */
  inline double *getGlobalBestOrder() { return m_globalBestOrder; }
};
}  // namespace discount