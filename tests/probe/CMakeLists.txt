add_library(
  obs-source-link-probe
  MODULE
  probe.cpp
  support.cpp
  visual-tests.cpp
  gallery.cpp
  storage-tests.cpp
  "${PROJECT_SOURCE_DIR}/src/obs/scene-adapter.cpp"
  "${PROJECT_SOURCE_DIR}/src/obs/collection-storage.cpp"
)
target_include_directories(obs-source-link-probe PRIVATE "${PROJECT_SOURCE_DIR}/src")
target_link_libraries(
  obs-source-link-probe
  PRIVATE source-link-core OBS::libobs OBS::obs-frontend-api Qt6::Core Qt6::Widgets plugin-support
)
set_target_properties(obs-source-link-probe PROPERTIES PREFIX "")
