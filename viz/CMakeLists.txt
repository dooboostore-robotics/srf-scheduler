# Viewer plugin (web). Built only where srf_viz::web exists, so this folder can be added from srf-scheduler's own CMakeLists
# (after srf-viz) or straight from an app viewer:
#   add_subdirectory(<srf-scheduler>/viz ${CMAKE_CURRENT_BINARY_DIR}/srf_scheduler_viz)
# Adding it twice is safe (the target is defined once). The panel only talks to the node's services, so it does not
# link srf_scheduler itself.
if(TARGET srf_viz::web AND NOT TARGET srf_scheduler_viz_web)
  add_library(srf_scheduler_viz_web STATIC web/srf_scheduler_web_plugins.cpp)
  add_library(srf_scheduler::viz_web ALIAS srf_scheduler_viz_web)
  target_include_directories(srf_scheduler_viz_web PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/web)
  target_link_libraries(srf_scheduler_viz_web PUBLIC srf_viz::web)
  target_compile_definitions(srf_scheduler_viz_web PRIVATE SRF_SCHEDULER_VIZ_WEB_WWW="${CMAKE_CURRENT_SOURCE_DIR}/web/www")
  target_compile_options(srf_scheduler_viz_web PRIVATE -Wall -Wextra -Wpedantic)
endif()
