cmake_minimum_required(VERSION 3.5)

# set the project name and version
project(discount VERSION 0.1)

add_custom_target(clean-cmake-files
   COMMAND ${CMAKE_COMMAND} -P clean-all.cmake
)

set(CMAKE_POSITION_INDEPENDENT_CODE ON)

set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR})
set(CMAKE_BUILD_TYPE Release)

# specify the C++ standard
set(CMAKE_CXX_STANDARD_REQUIRED 20)
set(CMAKE_CXX_STANDARD_REQUIRED True)

# source/include files
file(GLOB_RECURSE SOURCES ./src/**.cpp)
file(GLOB_RECURSE INCLUDES ./src/**.hpp)

set(SRCS ${SOURCES})
set(HEADERS ${INCLUDES})

# MPI
find_package(MPI REQUIRED)
set(CMAKE_CXX_COMPILE_FLAGS ${CMAKE_CXX_COMPILE_FLAGS} ${MPI_COMPILE_FLAGS})
set(CMAKE_CXX_LINK_FLAGS ${CMAKE_CXX_LINK_FLAGS} ${MPI_LINK_FLAGS})
include_directories(${MPI_INCLUDE_PATH})

set(Boost_USE_STATIC_LIBS ON)
INCLUDE_DIRECTORIES(${CMAKE_SOURCE_DIR})
INCLUDE_DIRECTORIES(${Boost_INCLUDE_DIRS})

if (NOT DEFINED BUILD_MODE)
   set(BUILD_MODE 1)
endif()

INCLUDE_DIRECTORIES(${CMAKE_SOURCE_DIR}/3rdParty/cadical)
INCLUDE_DIRECTORIES(${CMAKE_SOURCE_DIR}/3rdParty/d4/)
INCLUDE_DIRECTORIES(${CMAKE_SOURCE_DIR}/3rdParty/d4/3rdParty/bipe)
INCLUDE_DIRECTORIES(${CMAKE_SOURCE_DIR}/3rdParty/sharpsat-td/)

find_library(MPFR_LIB NAMES mpfr REQUIRED)
find_library(GMPXX_LIB NAMES gmpxx REQUIRED)
find_library(GMP_LIB NAMES gmp REQUIRED)

add_definitions(-DMPFR_USE_NO_MACRO )

set(sstdLibList ${CMAKE_SOURCE_DIR}/3rdParty/sharpsat-td/build/libsharpSAT.a ${MPFR_LIB} ${GMPXX_LIB} ${GMP_LIB})

set(libList ${CMAKE_SOURCE_DIR}/3rdParty/cadical/build/libcadical.a ${CMAKE_SOURCE_DIR}/3rdParty/d4/build/libd4.a ${sstdLibList}  ${MPI_LIBRARIES})
set(wnoOption -Wno-restrict -Wno-class-memaccess)

add_executable(discount ${SRCS} ${HEADERS})

# build.
if(${BUILD_MODE} EQUAL 1)
  message("Debug Mode")  
  target_compile_options(discount PUBLIC -DNOMAIN -std=c++20 -Wall -g -p -O2 ${wnoOption} -U NDEBUG)
  target_link_libraries (discount -lz -O2 -p -U NDEBUG -lgmpxx -lgmp ${libList})
  target_include_directories (discount PUBLIC ${CMAKE_CURRENT_SOURCE_DIR} MPI::MPI_CXX)
  install(FILES ${HEADER} DESTINATION include/${CMAKE_PROJECT_NAME}-debug)  
elseif(${BUILD_MODE} EQUAL 2)
  message("Static Mode")    
  target_compile_options(discount PUBLIC -DNOMAIN -std=c++20 -Wall -O3 ${wnoOption} -static)
  target_link_libraries (discount -lz -O3 -lgmpxx -lgmp ${libList} -static)
  target_include_directories (discount PUBLIC ${CMAKE_CURRENT_SOURCE_DIR} MPI::MPI_CXX)
  install(FILES ${HEADER} DESTINATION include/${CMAKE_PROJECT_NAME}-static)
elseif(${BUILD_MODE} EQUAL 3)
  message("Profil Mode")  
  target_compile_options(discount PUBLIC -DNOMAIN -std=c++20 -Wall -O2 -p ${wnoOption} -U NDEBUG)
  target_link_libraries (discount -lz -O2 -p -lgmpxx -lgmp ${libList} -U NDEBUG)
  target_include_directories (discount PUBLIC ${CMAKE_CURRENT_SOURCE_DIR} MPI::MPI_CXX)
  install(FILES ${HEADER} DESTINATION include/${CMAKE_PROJECT_NAME}-profile)
else()  
  message("Standard Mode")  
  target_compile_options(discount PUBLIC -DNOMAIN -std=c++20 -Wall -O3 ${wnoOption})
  target_link_libraries (discount -lz -O3 -lgmpxx -lgmp ${libList})
  target_include_directories (discount PUBLIC ${CMAKE_CURRENT_SOURCE_DIR} MPI::MPI_CXX)
  install(FILES ${HEADER} DESTINATION include/${CMAKE_PROJECT_NAME})
endif()

file(GLOB cmake_generated ${CMAKE_SOURCE_DIR}/src/*~)

foreach(file ${cmake_generated})

  if (EXISTS ${file})
     file(REMOVE_RECURSE ${file})
  endif()

endforeach(file)
