# discount

discount (distributed model counter) is a C++ tool designed for parallelized knowledge compilation and model counting.

## Requirements

- **C++**: discount is implemented in C++ and requires a C++ compiler.
- **CMake**: Used to manage the build process.
- **MPI Library**: An MPI (Message Passing Interface) library is required for parallel execution. Ensure **MPI** is installed and accessible (e.g., `mpirun`).

## Installation

### Compilation

To compile the program, use **CMake** with the provided **build.sh** script:

```bash
./build.sh
```

This will configure and compile the program, creating an executable named **discount** in the **build** directory.

### Running discount

To execute discount, ensure MPI is available. Below is an example of running discount with **mpirun**:

```bash
mpirun -np 4 ./build/discount instances/wcnf1.cnf
```

In this example, **-np 4** specifies 1 master process and 3 worker processes.


This is the command line to run **discount** behind **valgrind**:

```bash
mpirun -np 4 xterm -e bash -c 'valgrind ./build/discount -m counter -i /tmp/1test.cnf -cube-generator-partial-order-heuristic tree-decomposition -cube-generator-branching-heuristic vsads -counter-partial-order-heuristic compute; sleep 100'
```