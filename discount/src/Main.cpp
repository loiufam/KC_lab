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

#include <mpi.h>
#include <stdio.h>
#include <stdlib.h>

#include <boost/math/special_functions/math_fwd.hpp>
#include <boost/multiprecision/gmp.hpp>
#include <cassert>
#include <iostream>

#include "src/agent/Master.hpp"
#include "src/agent/Worker.hpp"
#include "src/formula/ParserDimacs.hpp"

namespace mpz = boost::multiprecision;

int main(int argc, char **argv) {
  if (argc < 3) {
    discount::Option::help(argc, argv);
    return EXIT_FAILURE;
  }

  int process_Rank, world_size;

  MPI_Init(&argc, &argv);
  MPI_Comm_rank(MPI_COMM_WORLD, &process_Rank);
  MPI_Comm_size(MPI_COMM_WORLD, &world_size);

  // parse the option from the command line.
  discount::Option *option = discount::Option::parse(argc, argv);
  assert(option);

  if (process_Rank == 0) {
    option->display(std::cout);

    discount::Formula *formula =
        discount::ParserDimacs::parserDIMACS(option->getPathCnf());
    discount::Master master(process_Rank, formula, world_size);
    master.run(*option);
    delete formula;
  } else {
    discount::Worker worker(process_Rank, 0);
    worker.run(*option);
  }

  MPI_Barrier(MPI_COMM_WORLD);
  MPI_Finalize();

  delete option;

  return EXIT_SUCCESS;
}