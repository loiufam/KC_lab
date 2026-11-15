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

#include <mpi.h>

#include <cassert>

#include "src/sat-solver/WrapperSatSolver.hpp"

namespace discount {
class Task {
 public:
  MPI_Request sendRequest;
  MPI_Request recvRequest;
  int idWorker;
};

class TaskSolverSAT : public Task {
 public:
  Lit *lits;
  unsigned sizeLits;
  SatSolverResult result;

  TaskSolverSAT() {
    lits = NULL;
    sizeLits = 0;
  }
  TaskSolverSAT(unsigned nbVar, int idW) {
    lits = new Lit[nbVar + 2];
    idWorker = idW;
    sizeLits = 0;
  }
  ~TaskSolverSAT() { delete[] lits; }

  /**
   * @brief Initialize the array where are stores the literals.
   *
   * @param nbVar is the size of the array (i.e. the number of variables).
   * @param idW is the rank of the worker we associate to this task.
   */
  void init(unsigned nbVar, int idW) {
    assert(!lits);
    lits = new Lit[nbVar];
    idWorker = idW;
  }
};

class TaskCounter : public Task {
 public:
  Lit *lits = NULL;
  unsigned sizeLits;

  unsigned capacity;
  unsigned size;
  unsigned done;

  TaskCounter() {
    lits = NULL;
    sizeLits = 0;
    done = capacity = size = 0;
  }
  TaskCounter(unsigned nbVar, int idW) {
    lits = new Lit[nbVar + 2];
    idWorker = idW;
    sizeLits = 0;
    capacity = size = 0;
  }

  ~TaskCounter() {
    if (lits) {
      delete[] lits;
    }
  }

  /**
   * @brief Initialize the array where are stores the literals.
   *
   * @param nbVar is the size of the array (i.e. the number of variables).
   * @param idW is the rank of the worker we associate to this task.
   */
  void init(unsigned nbVar, int idW) {
    assert(!lits);
    lits = new Lit[nbVar + 2];
    idWorker = idW;
  }
};
}  // namespace discount