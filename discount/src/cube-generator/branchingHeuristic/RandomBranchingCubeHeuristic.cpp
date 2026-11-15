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

#include "RandomBranchingCubeHeuristic.hpp"

namespace discount {
/**
 * @brief RandomBranchingCubeHeuristic::RandomBranchingCubeHeuristic
 * implementation.
 */
RandomBranchingCubeHeuristic::RandomBranchingCubeHeuristic(Formula *formula) {
  m_nbVariables = formula->getNbVar();
  m_marked.resize(formula->getNbVar() + 1, false);
}  // constructor

/**
 * @brief RandomBranchingCubeHeuristic::next implementation.
 */
Var RandomBranchingCubeHeuristic::next(const std::vector<Lit> &lits,
                                       PartialOrderHeuristic *partialOrder) {
  std::vector<Var> bestVariables;
  unsigned currentLevel = -1;

  // mark the literals of the cube.
  for (auto &l : lits) m_marked[l.var()] = true;

  // collect the set of best literals regarding the partial order.
  for (unsigned i = 1; i <= m_nbVariables; i++) {
    if (m_marked[i]) continue;

    if (currentLevel > partialOrder->getLevel(i)) {
      currentLevel = partialOrder->getLevel(i);
      bestVariables.clear();
    }

    if (currentLevel == partialOrder->getLevel(i)) bestVariables.push_back(i);
  }

  // unmark!
  for (auto &l : lits) m_marked[l.var()] = false;

  if (!bestVariables.size()) return var_Undef;
  return bestVariables[random() % bestVariables.size()];
}  // next
}  // namespace discount