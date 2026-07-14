cmake_minimum_required(VERSION 3.16)

project(PruebaMPI CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# 1. Buscar las dependencias exactas que usa este ejercicio
find_package(fmt CONFIG REQUIRED)
find_package(MPI REQUIRED)

# 2. Definir el ejecutable unico de la prueba
add_executable(prueba-frecuencias main.cpp)

# 3. Enlazar las cabeceras y librerias directamente como en tus clases
target_link_libraries(prueba-frecuencias PRIVATE 
    fmt::fmt 
    MPI::MPI_CXX
)