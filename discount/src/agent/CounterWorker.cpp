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

#include "CounterWorker.hpp"

#include <mpi.h>

#include "src/counter/WrapperCounter.hpp"

namespace discount {
/**
 * @brief CounterWorker::CounterWorker implementation.
 */
CounterWorker::CounterWorker(int id, int idMaster, Formula *formula) {
  m_id = id;
  m_idMaster = idMaster;
  m_formula = formula;
  std::cout << "c [COUNTER WORKER " << m_id
            << "] Constructor, the id of the master is: " << m_idMaster << '\n';
}  // constructor

/**
 * @brief CounterWorker::run implementation.
 */
void CounterWorker::run(const Option &option) {
  std::cout << "c [COUNTER WORKER " << m_id << "] Start the counter mode.\n";
  int *lits = new int[m_formula->getNbVar() + 1];  // + 0
  WrapperCounter *counter = WrapperCounter::makeCounter(
      static_cast<const OptionCounter &>(option), m_formula->getType());
  counter->initCounter(m_formula, static_cast<const OptionCounter &>(option));

  // ask for cubes.
  while (true) {
    MPI_Status status;
    MPI_Recv(lits, 1 + m_formula->getNbVar(), MPI_INT, m_idMaster, MPI_ANY_TAG,
             MPI_COMM_WORLD, &status);
    int count;
    MPI_Get_count(&status, MPI_INT, &count);
    if (!count) break;

    // call the SAT solver and give an answer to the master.
    std::vector<Lit> assums;
    for (int i = 0; i < count; i++)
      if (lits[i]) assums.push_back((Lit){lits[i]});

    counter->countAndAccumulate(assums);

    if (option.verbosity)
      std::cout << "c [COUNTER WORKER " << m_id
                << "] model count = " << counter->getStoreCount() << "\n";

    // we don't care the msg, we only have to notify the work is done
    int ret = 0;
    MPI_Send(&ret, 1, MPI_INT, m_idMaster, 0, MPI_COMM_WORLD);
  }

  // send the accumulated count to the master.
  std::string strCount = counter->getStoreCount();
  int sizeStrCount = strCount.size();
  MPI_Send(&sizeStrCount, 1, MPI_INT, m_idMaster, 0, MPI_COMM_WORLD);
  MPI_Send(strCount.c_str(), sizeStrCount + 1, MPI_CHAR, m_idMaster, 0,
           MPI_COMM_WORLD);

  std::cout << "c [COUNTER WORKER " << m_id << "] Stop the counter mode.\n";
  delete[] lits;
  delete counter;
}  // run
}  // namespace discount