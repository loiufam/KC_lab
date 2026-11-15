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

#include "Worker.hpp"

#include <mpi.h>

#include "CounterWorker.hpp"
#include "MessageInformation.hpp"
#include "SatSolverWorker.hpp"
#include "TreeDecompositionWorker.hpp"
#include "src/option/OptionCounter.hpp"

#define LOG_DEBUG_WORKER 1

namespace discount {
/**
 * @brief Worker::Worker implementation.
 */
Worker::Worker(int id, int idMaster) {
  m_id = id;
  m_idMaster = idMaster;
  std::cout << "c [WORKER " << m_id
            << "] Constructor, the id of the master is: " << m_idMaster << '\n';
}  // constructor

/**
 * @brief Worker::rbcWCNF implementation.
 */
Formula *Worker::rbcWCNF() {
  // wait for the formula under consideration.
  unsigned data[4];
  MPI_Bcast(data, 4, MPI_UNSIGNED, m_idMaster, MPI_COMM_WORLD);

  int bufferSize = data[1] * sizeof(int) + data[2] * sizeof(int) + data[3];
  char *buffer = new char[bufferSize];

  MPI_Bcast(buffer, bufferSize, MPI_PACKED, m_idMaster, MPI_COMM_WORLD);

  int *rawClauses = new int[data[1]];
  int *coupleLitWeight = new int[data[2]];
  char *weigths = new char[data[3] + 1];

  int position = 0;
  MPI_Unpack(buffer, bufferSize, &position, rawClauses, data[1], MPI_INT,
             MPI_COMM_WORLD);
  MPI_Unpack(buffer, bufferSize, &position, coupleLitWeight, data[2], MPI_INT,
             MPI_COMM_WORLD);
  MPI_Unpack(buffer, bufferSize, &position, weigths, data[3], MPI_CHAR,
             MPI_COMM_WORLD);

  // init the formula: start by the weights.
  std::vector<mpz::mpf_float> weightLits((data[0] + 1) << 1, 1);
  std::vector<mpz::mpf_float> weightVars(data[0] + 1, 0);
  std::vector<Var> projected;

  unsigned posInWeights = 0;
  for (unsigned i = 0; i < data[2]; i += 2) {
    Lit l = Lit::makeLit(abs(coupleLitWeight[i]), coupleLitWeight[i] < 0);
    char saveC = weigths[posInWeights + coupleLitWeight[i + 1]];
    weigths[posInWeights + coupleLitWeight[i + 1]] = '\0';
    weightLits[l.intern()] = mpz::mpf_float((char *)&weigths[posInWeights]);
    weigths[posInWeights + coupleLitWeight[i + 1]] = saveC;
    posInWeights += coupleLitWeight[i + 1];
  }

  // now, get the clause.
  std::vector<std::vector<Lit>> clauses;
  unsigned posInClauses = 0;
  while (posInClauses < data[1]) {
    clauses.push_back(std::vector<Lit>());
    for (; rawClauses[posInClauses]; posInClauses++) {
      int lHuman = rawClauses[posInClauses];
      clauses.back().push_back(Lit::makeLit(abs(lHuman), lHuman < 0));
    }
    posInClauses++;
  }

  delete[] buffer;
  delete[] rawClauses;
  delete[] weigths;
  delete[] coupleLitWeight;

  // check if is float or int weighted CNF
  bool isInt = true;
  for (auto w : weightLits)
    if (mpz::round(w) != w) {
      isInt = false;
      break;
    }

  if (isInt) {
    std::vector<mpz::mpz_int> weights;
    for (auto w : weightLits) weights.push_back(mpz::mpz_int(mpz::round(w)));

    return new WeightedCNF<mpz::mpz_int>(data[0], weights, projected, clauses);
  }

  return new WeightedCNF<mpz::mpf_float>(data[0], weightLits, projected,
                                         clauses);
}  // rbcWCNF

/**
 * @brief Worker::run implementation.
 */
void Worker::run(const Option &option) {
  // get the formula from the master
  Formula *formula = rbcWCNF();
  std::vector<double> localBestOrder, globalBestOrder;

  // ask for a job :)
  bool stillRequiered = true;
  while (stillRequiered) {
    int msg;
    MPI_Recv(&msg, 1, MPI_INT, m_idMaster, MPI_ANY_TAG, MPI_COMM_WORLD,
             MPI_STATUS_IGNORE);

    switch (msg) {
      case MSG_TASK_SAT: {
        SatSolverWorker satSoverWorker(m_id, m_idMaster, formula);
        satSoverWorker.run(option);
        break;
      }
      case MSG_TASK_COUNT: {
        CounterWorker counterWorker(m_id, m_idMaster, formula);

        OptionCounter counterOption =
            static_cast<const OptionCounter &>(option);
        if (counterOption.getPartialOrderCounter() ==
            OptionCounter::PARTIAL_ORDER_SHARE)
          counterOption.setPartialOrder(globalBestOrder);
        else
          counterOption.setPartialOrder(localBestOrder);

        counterWorker.run(counterOption);
        break;
      }
      case MSG_TASK_TREE_DECOMP: {
        TreeDecompositionWorker treeDecompWorker(m_id, m_idMaster, formula);

        if (option.getMethodType() == option::METHOD_COUNTER)
          treeDecompWorker.run(static_cast<const OptionCounter &>(option)
                                   .getOptionCubeGenerator());
        else
          treeDecompWorker.run(option);

        // retrieve the computed partial order.
        localBestOrder.resize(formula->getNbVar() + 1, 1);
        globalBestOrder.resize(formula->getNbVar() + 1, 1);

        double *tmp = treeDecompWorker.getLocalBestOrder();
        for (unsigned i = 0; tmp && i < localBestOrder.size(); i++)
          localBestOrder[i] = (unsigned)tmp[i];

        tmp = treeDecompWorker.getGlobalBestOrder();
        for (unsigned i = 0; tmp && i < globalBestOrder.size(); i++)
          globalBestOrder[i] = (unsigned)tmp[i];

        break;
      }
      case MSG_STOP: {
        stillRequiered = false;
        break;
      }
    }
  }

#if LOG_DEBUG_WORKER
  std::cout << "c [WORKER " << m_id << "] STOP.\n";
#endif
  delete formula;
}  // run

}  // namespace discount