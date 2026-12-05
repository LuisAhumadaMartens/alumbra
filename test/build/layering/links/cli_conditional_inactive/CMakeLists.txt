cmake_minimum_required(VERSION 3.28)
project(AlumbraLayeringCliConditionalInactive LANGUAGES NONE)
include("${CMAKE_CURRENT_LIST_DIR}/../cli_common.cmake")

target_link_libraries(alumbra_cli INTERFACE
  "$<$<CONFIG:Release>:umbra::player>")
alumbra_write_link_graph("${CMAKE_BINARY_DIR}/link-graph.tsv")
