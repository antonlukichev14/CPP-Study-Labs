cmake_minimum_required(VERSION 3.20)

project(AlgorithmDesignAndAnalysis LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

include(CTest)

add_subdirectory(lab01-Hammurabi)
add_subdirectory(lab02-DynamicArray)
add_subdirectory(lab03-QuickSort)
add_subdirectory(lab04-MemoryManager)
add_subdirectory(lab05-Dice)
