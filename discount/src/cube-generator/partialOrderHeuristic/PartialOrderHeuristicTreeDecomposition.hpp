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

#include "PartialOrderHeuristic.hpp"
#include "src/formula/Formula.hpp"

namespace discount {
class PartialOrderHeuristicTreeDecomposition : public PartialOrderHeuristic {
 private:
  std::vector<double> m_level;

  PartialOrderHeuristicTreeDecomposition() {}  // remove this constructor.

 public:
  /**
   * @brief Initializes the partial order by computing a tree decomposition
   * using the flow-cutter algorithm in a distributed manner.
   *
   * This constructor processes the given CNF formula to generate a tree
   * decomposition, which is then used to establish the corresponding
   * partial order. The computation is distributed among multiple workers,
   * coordinated by a root process.
   *
   * @param[in] formula The CNF formula for which the tree decomposition and
   * partial order are computed.
   * @param[in] id_root The identifier of the root process responsible for
   * lanaging the decomposition.
   * @param[in] id_workers A vector containing the identifiers of worker
   * processes participating in the computation.
   */
  PartialOrderHeuristicTreeDecomposition(Formula *formula, int id_root,
                                         std::vector<int> id_workers);

  /**
   * @brief Method for getting the level of a given variable.
   *
   * @param[in] v The variable for which to get the level.
   *
   * @return The level of the variable `v`.
   */
  double getLevel(Var v) override;
};
}  // namespace discount