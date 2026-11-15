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

#include "3rdParty/d4/src/formulaManager/cnf/CnfManagerDyn.hpp"
#include "3rdParty/d4/src/heuristics/branchingHeuristic/BranchingHeuristicClassic.hpp"
#include "3rdParty/d4/src/problem/cnf/ProblemManagerCnf.hpp"
#include "3rdParty/d4/src/solvers/cnf/WrapperMinisat.hpp"
#include "BranchingCubeHeuristic.hpp"

namespace discount {
class D4BranchingCubeHeuristic : public BranchingCubeHeuristic {
 private:
  unsigned m_nbVariables;
  std::vector<bool> m_marked;

  d4::BranchingHeuristicClassic *m_heuristic;
  d4::ProblemManagerCnf *m_problemManager;
  d4::CnfManagerDyn *m_cnfManager;
  d4::WrapperMinisat *m_solver;

  D4BranchingCubeHeuristic() {}  // remove the default constructor.

 public:
  /**
   * @brief Construct.
   *
   * @param formula is the formula on which we are working.
   */
  D4BranchingCubeHeuristic(
      Formula *formula,
      const OptionCubeGenerator::BranchingCubeHeuristic option);

  /**
   * @brief Destroy the D4BranchingCubeHeuristic object
   */
  ~D4BranchingCubeHeuristic();

  Var next(const std::vector<Lit> &lits,
           PartialOrderHeuristic *partialOrder) override;
};
}  // namespace discount