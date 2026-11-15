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

namespace discount {
class CounterWorker : public Agent {
 private:
  int m_idMaster;
  Formula *m_formula;

 public:
  /**
   * @brief Constructs a SAT solver worker instance with a unique ID and a
   * master process ID.
   *
   * @param id The unique identifier for this worker.
   * @param idMaster The identifier of the master process this worker reports
   * to.
   * @param[in] formula is the formula we want to solver.
   */
  CounterWorker(int id, int idMaster, Formula *formula);

  /**
   * @brief Executes the main routine of the worker process.
   *
   * This function implements the core logic for the worker process. It
   * continuously waits for cubes to process, solves them, and returns the
   * computed model counts. The worker keeps running until it receives a
   * termination signal.
   *
   * @param option The configuration options for the worker process.
   */
  void run(const Option &option) override;
};
}  // namespace discount