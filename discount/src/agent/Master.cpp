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

#include "Master.hpp"

#include <mpi.h>

#include <boost/math/special_functions/math_fwd.hpp>
#include <boost/multiprecision/gmp.hpp>
#include <csignal>

#include "3rdParty/bipe/src/bipartition/methods/Method.hpp"
#include "3rdParty/bipe/src/reducer/Method.hpp"
#include "MessageInformation.hpp"
#include "src/cube-generator/CubeGenerator.hpp"
#include "src/option/OptionCounter.hpp"
#include "src/option/OptionCubeGenerator.hpp"

namespace discount {
namespace mpz = boost::multiprecision;

/**
 * @brief Master::Master implementation.
 */
Master::Master(int id, Formula *formula, int worldSize) {
  std::cout << "c [MASTER " << id << "] Constructor\n";
  m_worldSize = worldSize;
  m_id = id;
  m_formula = formula;
}  // constructor

/**
 * @brief Master::bcWCNF implementation. */
void Master::bcWCNF(Formula *formula) {
  // Computes the total number of integer sent to the workers.
  std::vector<int> rawClauses;
  for (auto &cl : formula->getClauses()) {
    for (auto &l : cl) rawClauses.push_back(l.human());
    rawClauses.push_back(0);
  }

  std::vector<int> coupleLitSizeStr;
  std::vector<char> weights;
  formula->serializeWeightedLits(weights, coupleLitSizeStr);

  // pack the message.
  int bufferSize = 1 + rawClauses.size() * sizeof(int) /* clauses */ +
                   coupleLitSizeStr.size() * sizeof(int) /*lits diff 0*/ +
                   weights.size() * sizeof(char) /* weights*/;
  char *buffer = new char[bufferSize];

  int position = 0;
  MPI_Pack(rawClauses.data(), rawClauses.size(), MPI_INT, buffer, bufferSize,
           &position, MPI_COMM_WORLD);
  MPI_Pack(coupleLitSizeStr.data(), coupleLitSizeStr.size(), MPI_INT, buffer,
           bufferSize, &position, MPI_COMM_WORLD);
  MPI_Pack(weights.data(), weights.size(), MPI_CHAR, buffer, bufferSize,
           &position, MPI_COMM_WORLD);

  unsigned data[4] = {formula->getNbVar(), (unsigned)rawClauses.size(),
                      (unsigned)coupleLitSizeStr.size(),
                      (unsigned)weights.size()};

  MPI_Bcast(data, 4, MPI_UNSIGNED, m_id, MPI_COMM_WORLD);
  MPI_Bcast(buffer, position, MPI_PACKED, m_id, MPI_COMM_WORLD);
  delete[] buffer;
}  // bcWCNF

/**
 * @brief template <typename T> Master::modelCounter implementation.
 * */
template <typename T>
void Master::modelCounter(Formula *formula,
                          std::vector<std::vector<Lit>> &cubes) {
  // contact the workers in order to reach them (we suppose that all the
  // workers are waiting for instructions).
  simpleBroadcastInt(MSG_TASK_COUNT, m_id, m_worldSize);

  std::vector<int> taskIdxRunning;
  std::vector<int> availableWorker;
  std::vector<TaskCounter> taskPull(m_worldSize);

  for (int i = 0; i < m_worldSize; i++) {
    if (i == m_id) continue;
    taskPull[i].init(formula->getNbVar() + 1, i);
    availableWorker.push_back(i);
  }

  unsigned posCube = 0;
  while (posCube < cubes.size() || taskIdxRunning.size()) {
    // check if we can send a cube to a worker.
    if (posCube < cubes.size() && availableWorker.size()) {
      // if (!(posCube % 100))
      std::cout << "c [MASTER] " << posCube << '/' << cubes.size()
                << ":::: size = " << cubes[posCube].size() << '\n';
      int worker = availableWorker.back();
      availableWorker.pop_back();

      // copy the cube to the associated worker.
      TaskCounter &tw = taskPull[worker];
      for (unsigned i = 0; i < cubes[posCube].size(); i++)
        tw.lits[i] = cubes[posCube][i];

      tw.lits[cubes[posCube].size()] =
          Lit::makeLit(0, 0);  // put zero at the end.
      tw.sizeLits = cubes[posCube].size() + 1;
      posCube++;

      MPI_Isend(tw.lits, tw.sizeLits, MPI_INT, tw.idWorker, 0, MPI_COMM_WORLD,
                &tw.sendRequest);
      MPI_Irecv(&tw.done, 1, MPI_INT, tw.idWorker, 0, MPI_COMM_WORLD,
                &tw.recvRequest);

      taskIdxRunning.push_back(tw.idWorker);
    }

    // check if some workers are done with their work.
    unsigned j = 0;
    for (unsigned i = 0; i < taskIdxRunning.size(); i++) {
      TaskCounter &t = taskPull[taskIdxRunning[i]];
      int flag;
      MPI_Test(&t.recvRequest, &flag, MPI_STATUS_IGNORE);

      if (!flag)
        taskIdxRunning[j++] = taskIdxRunning[i];
      else {
        MPI_Wait(&t.sendRequest, MPI_STATUS_IGNORE);
        MPI_Wait(&t.recvRequest, MPI_STATUS_IGNORE);
        // we don't need the msg

        availableWorker.push_back(taskIdxRunning[i]);
        t.sizeLits = 0;
      }
    }
    taskIdxRunning.resize(j);
  }

  // Notify the workers that the counter mode has completed.
  for (int rank = 0; rank < m_worldSize; rank++) {
    if (rank == m_id) continue;
    int msg = MSG_TASK_STOP;
    MPI_Send(&msg, 0, MPI_INT, rank, 0, MPI_COMM_WORLD);
  }

  // get the accumulated count from the workers.
  T count = 0;
  for (int rank = 0; rank < m_worldSize; rank++) {
    if (rank == m_id) continue;
    MPI_Status status;
    int sizeCount;
    MPI_Recv(&sizeCount, 1, MPI_INT, rank, MPI_ANY_TAG, MPI_COMM_WORLD,
             &status);

    char strCount[sizeCount + 1];
    MPI_Recv(strCount, sizeCount + 1, MPI_CHAR, rank, MPI_ANY_TAG,
             MPI_COMM_WORLD, &status);

    T tmpCount = T(std::string(strCount));
    count += tmpCount;
  }

  std::cout << "s " << count << '\n';
}  // modelCounter

// Explicit instantiations
template void Master::modelCounter<mpz::mpf_float>(
    Formula *formula, std::vector<std::vector<Lit>> &cubes);
template void Master::modelCounter<mpz::mpz_int>(
    Formula *formula, std::vector<std::vector<Lit>> &cubes);

void *isRunning = nullptr;
void computePreprocEquiv(const Option &option, Formula *formula) {
  std::cout
      << "c [MASTER]"
      << "Use BiPe in order to compute an equivalent formula using "
         "vivification, occurrence elimnation and backbone simplification.\n";

  std::vector<Var> protect, selected;
  selected = formula->getProjectedVar();
  if (!selected.size())
    for (unsigned i = 1; i <= formula->getNbVar(); i++) selected.push_back(i);

  std::vector<double> tmp(formula->getNbVar() + 1, 1.0);
  bipe::Problem pb(formula->getNbVar(), tmp, selected, protect);
  std::vector<std::vector<bipe::Lit>> &clauses = pb.getClauses();
  for (auto &cl : formula->getClauses()) {
    clauses.push_back({});
    for (auto l : cl)
      clauses.back().push_back(bipe::Lit::makeLit(l.var(), l.sign()));
  }

  // call the preprocessor to compute the backbone.
  bipe::bipartition::Method bb;
  std::vector<bipe::Gate> gates;
  std::vector<std::vector<bool>> setOfModels;

  unsigned timeout = option.getPreprocTimeout();
  std::cerr << "c [PREPOC BACKBONE] Is running for at most " << timeout
            << " seconds\n";

  // change the handler.
  isRunning = &bb;
  void (*handler)(int) = [](int s) {
    if (isRunning) ((bipe::bipartition::Method *)isRunning)->interrupt();
  };
  signal(SIGALRM, handler);
  alarm(timeout);

  bipe::bipartition::OptionBackbone optionBackbone(false, 0, true, "glucose");
  bool res =
      bb.simplifyBackbone(pb, optionBackbone, gates, std::cout, setOfModels);
  isRunning = nullptr;

  if (!res)
    std::cout << "c [PREPOC BACKBONE] The preproc has been stopped before "
                 "the end\n";

  // the list of unit literals.
  for (auto g : gates)
    clauses.push_back({bipe::Lit::makeLit(g.output.var(), g.output.sign())});

  // create the problem from the reducer side.
  bipe::reducer::Method *rm =
      bipe::reducer::Method::makeMethod("combinaison", std::cout);

  rm->run(formula->getNbVar(), clauses, 10, true, clauses);
  std::vector<std::vector<Lit>> &clausesAfter = formula->getClauses();
  clausesAfter.clear();

  for (auto &cl : clauses) {
    clausesAfter.push_back({});
    for (auto &l : cl)
      clausesAfter.back().push_back(Lit::makeLit(l.var(), l.sign()));
  }

  delete rm;
}

/**
 * @brief Master::run implementation.
 */
void Master::run(const Option &option) {
  if (option.getPreproc() == Option::PREPROC_EQUIV)
    computePreprocEquiv(option, m_formula);

  m_formula->getInfoFormula();
  bcWCNF(m_formula);

  std::vector<int> workers;
  for (int i = 0; i < m_worldSize; i++)
    if (i != m_id) workers.push_back(i);

  OptionCubeGenerator optionCubeGenerator;
  switch (option.getMethodType()) {
    case option::METHOD_CUBE_GENERATOR:
      optionCubeGenerator = static_cast<const OptionCubeGenerator &>(option);
      break;
    case option::METHOD_COUNTER:
      optionCubeGenerator =
          static_cast<const OptionCounter &>(option).getOptionCubeGenerator();
  }

  std::vector<std::vector<Lit>> cubes;
  CubeGenerator *generator = new CubeGenerator(m_id, workers);

  std::cout << "c [MASTER] The number of cubes to generate is: "
            << (m_worldSize - 1) * optionCubeGenerator.getNbCubeByWorker()
            << '\n';

  generator->generate(
      m_formula, cubes, optionCubeGenerator,
      optionCubeGenerator.getNbCubeByWorker() * (m_worldSize - 1));

  switch (option.getMethodType()) {
    case option::METHOD_CUBE_GENERATOR: {
      std::cout << "c [MASTER] Only generate the cubes.\n";
      for (auto &c : cubes) {
        std::cout << "cube: ";
        for (auto &l : c) std::cout << l << " ";
        std::cout << '\n';
      }

      break;
    }
    case option::METHOD_COUNTER: {
      std::cout << "c [MASTER] Count the number of "
                << ((m_formula->getType() == MP_FLOAT) ? "weighed " : "")
                << "models.\n";
      if (m_formula->getType() == MP_FLOAT)
        modelCounter<mpz::mpf_float>(m_formula, cubes);
      else
        modelCounter<mpz::mpz_int>(m_formula, cubes);
      break;
    }
  }

  for (int i = 0; i < m_worldSize; i++) {
    int msg = MSG_STOP;
    if (i != m_id) MPI_Send(&msg, 1, MPI_INT, i, 0, MPI_COMM_WORLD);
  }

  std::cout << "c [MASTER " << m_id << "] Done\n";
  delete generator;
}  // run

}  // namespace discount