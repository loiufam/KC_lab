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

namespace discount {

namespace mpz = boost::multiprecision;

class Worker : public Agent {
 private:
  int m_idMaster;

 public:
  /**
   * @brief Constructs a Worker instance with a unique ID and a master process
   * ID.
   *
   * @param id The unique identifier for this worker.
   * @param idMaster The identifier of the master process this worker reports
   * to.
   */
  Worker(int id, int idMaster);

  /**
   * @brief Retrieves a formula from the master process.
   *
   * This function receives a broadcasted formula sent by the master process.
   *
   * @return The formula received from the master.
   */
  Formula *rbcWCNF();

  /**
   * @brief Executes the main routine of the worker process.
   *
   * This function contains the core logic for running the worker process.
   *
   * @param option is the list of options.
   */
  void run(const Option &option);
};
}  // namespace discount