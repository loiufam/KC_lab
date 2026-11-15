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

#include "SatSolverWorker.hpp"

#include <mpi.h>

#include "src/sat-solver/WrapperSatSolver.hpp"

namespace discount {

/**
 * @brief SatSolverWorker::SatSolverWorker implementation.
 */
SatSolverWorker::SatSolverWorker(int id, int idMaster, Formula *formula) {
  m_id = id;
  m_idMaster = idMaster;
  m_formula = formula;
  std::cout << "c [SOLVER WORKER " << m_id
            << "] Constructor, the id of the master is: " << m_idMaster << '\n';
}  // constructor

/**
 * @brief SatSolverWorker::run implementation.
 */
void SatSolverWorker::run(const Option &option) {
  std::cout << "c [SOLVER WORKER " << m_id << "] Start the SAT mode.\n";
  int *lits = new int[m_formula->getNbVar()];

  // create the SAT solver with the given formula given as parameter.
  WrapperSatSolver *solver = WrapperSatSolver::makeWrapperSatSolver(
      (discount::OptionWrapperSatSolver){discount::CADICAL}, std::cout);
  solver->setCnf(m_formula->getNbVar(), m_formula->getClauses());

  // ask for cubes.
  while (true) {
    MPI_Status status;
    MPI_Recv(lits, m_formula->getNbVar(), MPI_INT, m_idMaster, MPI_ANY_TAG,
             MPI_COMM_WORLD, &status);
    int count;
    MPI_Get_count(&status, MPI_INT, &count);
    if (!count) break;

    // call the SAT solver and give an answer to the master.
    std::vector<Lit> assums;
    for (int i = 0; i < count; i++) {
      assums.push_back((Lit){lits[i]});
    }
    int ret = RESULT_SOLVER_UNS;
    if (solver->solve(assums)) ret = RESULT_SOLVER_SAT;
    MPI_Send(&ret, 1, MPI_INT, m_idMaster, 0, MPI_COMM_WORLD);
  }

  std::cout << "c [SOLVER WORKER " << m_id << "] Stop the SAT mode.\n";
  delete[] lits;
  delete solver;
}  // run

}  // namespace discount