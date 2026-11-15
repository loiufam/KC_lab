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

#include "PartialOrderHeuristicTreeDecomposition.hpp"

#include <mpi.h>

#include <cassert>

#include "src/agent/MessageInformation.hpp"

namespace discount {

/**
 * @brief
 * PartialOrderHeuristicTreeDecomposition::PartialOrderHeuristicTreeDecomposition
 * implementation.
 */
PartialOrderHeuristicTreeDecomposition::PartialOrderHeuristicTreeDecomposition(
    Formula *formula, int idRoot, std::vector<int> idWorkers) {
  std::cout << "c [PARTIAL ORDER CONSTRUCTOR] Tree Decomposition\n";
  // contact the workers in order to reach them (we suppose that all the workers
  // are waiting for instructions).
  for (auto &rank : idWorkers) {
    int msg = MSG_TASK_TREE_DECOMP;
    MPI_Send(&msg, 1, MPI_INT, rank, 0, MPI_COMM_WORLD);
  }

  // Get the group or processes of the default communicator
  MPI_Group world_group;
  MPI_Comm_group(MPI_COMM_WORLD, &world_group);

  int buffer[idWorkers.size() + 1];
  MPI_Gather(&idRoot, 1, MPI_INT, buffer, 1, MPI_INT, idRoot, MPI_COMM_WORLD);

  unsigned bestWorker = idRoot, bestTreeWidth = -1;
  for (auto &rank : idWorkers) {
    if ((unsigned)buffer[rank] < bestTreeWidth) {
      bestTreeWidth = (unsigned)buffer[rank];
      bestWorker = rank;
    }
    buffer[rank] = 0;
  }

  assert((unsigned)idRoot != bestWorker);

  // ask for the decomposition of the best worker.
  buffer[bestWorker] = 1;
  MPI_Scatter(buffer, 1, MPI_INT, &idRoot, 1, MPI_INT, idRoot, MPI_COMM_WORLD);

  // wait for the decomposition of the best worker.
  double *order = new double[formula->getNbVar() + 1];
  MPI_Recv(order, formula->getNbVar() + 1, MPI_DOUBLE, bestWorker, MPI_ANY_TAG,
           MPI_COMM_WORLD, NULL);

  // broad cast the best order to all the worker.
  MPI_Bcast(order, formula->getNbVar() + 1, MPI_DOUBLE, idRoot, MPI_COMM_WORLD);

  m_level.resize(formula->getNbVar() + 1);
  for (unsigned i = 0; i < formula->getNbVar() + 1; i++) m_level[i] = order[i];
  delete[] order;
}  // constructor

/**
 * @brief PartialOrderHeuristicTreeDecomposition::getLevel implementation.
 */
double PartialOrderHeuristicTreeDecomposition::getLevel(Var v) {
  return m_level[v];
}  // getLevel

}  // namespace discount
