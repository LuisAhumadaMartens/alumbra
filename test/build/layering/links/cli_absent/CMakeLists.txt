cmake_minimum_required(VERSION 3.28)
project(AlumbraLayeringCliAbsent LANGUAGES NONE)
include("${CMAKE_CURRENT_LIST_DIR}/../common.cmake")

alumbra_write_link_graph("${CMAKE_BINARY_DIR}/link-graph.tsv")
