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

#include "TreeDecompositionWorker.hpp"

#include <mpi.h>

#include "3rdParty/d4/src/configurations/ConfigurationPartialOrderHeuristic.hpp"
#include "3rdParty/d4/src/formulaManager/cnf/CnfManagerDyn.hpp"
#include "3rdParty/d4/src/heuristics/partialOrder/PartialOrderHeuristicTreeDecomp.hpp"
#include "3rdParty/d4/src/options/branchingHeuristic/OptionPartialOrderHeuristic.hpp"

namespace discount {
/**
 * @brief TreeDecompositionWorker::TreeDecompositionWorker implementation.
 */
TreeDecompositionWorker::TreeDecompositionWorker(int id, int idMaster,
                                                 Formula *formula) {
  m_id = id;
  m_idMaster = idMaster;
  m_formula = formula;
  m_localBestOrder = NULL;
  m_globalBestOrder = NULL;
  std::cout << "c [TREE-DECOMP WORKER " << m_id
            << "] Constructor, the id of the master is: " << m_idMaster << '\n';
}  // constructor

/**
 * @brief TreeDecompositionWorker::~TreeDecompositionWorker implementation.
 */
TreeDecompositionWorker::~TreeDecompositionWorker() {
  if (m_localBestOrder) delete[] m_localBestOrder;
  if (m_globalBestOrder) delete[] m_globalBestOrder;
}  // destructor

/**
 * @brief TreeDecompositionWorker::run implementation.
 */
void TreeDecompositionWorker::run(const Option &option) {
  // some clean-up if we run this program multiple times.
  if (m_localBestOrder) delete[] m_localBestOrder;
  if (m_globalBestOrder) delete[] m_globalBestOrder;

  std::cout << "c [TREE-DECOMP WORKER " << m_id
            << "] Start to compute the tree-width.\n";

  d4::ConfigurationPartialOrderHeuristic config;
  config.treeDecompositionMethod = d4::TREE_DECOMP_TREE_WIDTH;
  config.budget =
      static_cast<const OptionCubeGenerator &>(option).getBudgetTreeDecomp();
  config.seed = m_id;

  d4::OptionPartialOrderHeuristic options(config);

  std::vector<mpz::mpf_float> weightLit, weightVar;
  m_formula->getWeightsInFloat(weightLit, weightVar);
  std::vector<d4::Var> selected;
  d4::ProblemManagerCnf cnf(m_formula->getNbVar(), weightLit, weightVar,
                            selected);

  // get the CNF matrix.
  std::vector<std::vector<d4::Lit>> clauses;
  for (auto &cl : m_formula->getClauses()) {
    std::vector<d4::Lit> toAdd;
    for (auto &l : cl) toAdd.push_back(d4::Lit::makeLit(l.var(), l.sign()));
    clauses.push_back(toAdd);
  }

  cnf.setClauses(clauses);

  d4::CnfManagerDyn managerCnf(cnf);
  d4::PartialOrderHeuristicTreeDecomp *partialOrder =
      new d4::PartialOrderHeuristicTreeDecomp(options, managerCnf, std::cout);

  // get the tree width.
  int treeWidth = partialOrder->getTreeWidth();

  MPI_Gather(&treeWidth, 1, MPI_INT, NULL, 1, MPI_INT, m_idMaster,
             MPI_COMM_WORLD);

  int answer;
  MPI_Scatter(NULL, 1, MPI_INT, &answer, 1, MPI_INT, m_idMaster,
              MPI_COMM_WORLD);

  m_localBestOrder = new double[m_formula->getNbVar() + 1];
  *m_localBestOrder = 0;
  for (unsigned i = 1; i < m_formula->getNbVar() + 1; i++)
    m_localBestOrder[i] = partialOrder->getPartialOrder(i);

  // the best decomposition is sent to the master.
  if (answer) {
    MPI_Send(m_localBestOrder, m_formula->getNbVar() + 1, MPI_DOUBLE,
             m_idMaster, 0, MPI_COMM_WORLD);
  }

  // we get the best partial order from the master.
  m_globalBestOrder = new double[m_formula->getNbVar() + 1];
  MPI_Bcast(m_globalBestOrder, m_formula->getNbVar() + 1, MPI_DOUBLE,
            m_idMaster, MPI_COMM_WORLD);

  std::cout << "c [TREE-DECOMP WORKER " << m_id
            << "] Stop the tree-width mode.\n";
  delete (partialOrder);
}  // run
}  // namespace discount