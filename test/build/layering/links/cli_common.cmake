include("${ALUMBRA_SOURCE_DIR}/cmake/AlumbraLayering.cmake")
set(CMAKE_BUILD_TYPE Debug)

function(layering_fixture_library target name)
  add_library(${target} INTERFACE)
  add_library(${name} ALIAS ${target})
  set_target_properties(${target} PROPERTIES EXPORT_NAME "${name}")
endfunction()

layering_fixture_library(penumbra_interface penumbra::interface)
layering_fixture_library(penumbra_desktop penumbra::desktop)
target_link_libraries(penumbra_desktop INTERFACE penumbra::interface)

layering_fixture_library(umbra_player umbra::player)
target_link_libraries(umbra_player INTERFACE penumbra::interface)

layering_fixture_library(alumbra_player alumbra::player)
target_link_libraries(alumbra_player INTERFACE umbra::player penumbra::desktop)

layering_fixture_library(alumbra_desktop_ui alumbra::desktop_ui)
target_link_libraries(alumbra_desktop_ui INTERFACE umbra::player penumbra::desktop)

add_library(alumbra_cli INTERFACE)
set_target_properties(alumbra_cli PROPERTIES EXPORT_NAME "alumbra-cli")
target_link_libraries(alumbra_cli INTERFACE alumbra::player alumbra::desktop_ui)
