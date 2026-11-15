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

#include "WrapperSatSolverCadical.hpp"

#include "WrapperSatSolver.hpp"

namespace discount {

/**
 * @brief WrapperSatSolverCadical::WrapperSatSolverCadical implementation.
 */
WrapperSatSolverCadical::WrapperSatSolverCadical() {
  m_solver = new CaDiCaL::Solver;
}  // constructor.

/**
 * @brief WrapperSatSolverCadical::~WrapperSatSolverCadical implementation.
 */
WrapperSatSolverCadical::~WrapperSatSolverCadical() {
  delete m_solver;
}  // destructor

/**
 * @brief WrapperSatSolverCadical::setCnf implementation.
 */
void WrapperSatSolverCadical::setCnf(
    unsigned nbVar, const std::vector<std::vector<Lit>> &clauses) {
  for (auto &cl : clauses) {
    std::vector<int> addCl;
    for (auto &l : cl) addCl.push_back(l.human());
    m_solver->clause(addCl);
  }
}  // setCnf

/**
 * @brief WrapperSatSolverCadical::solve implementation.
 */
bool WrapperSatSolverCadical::solve(const std::vector<Lit> &assums) {
  for (auto l : assums) m_solver->assume(l.human());
  return m_solver->solve() == 10;
}  // solve
}  // namespace discount