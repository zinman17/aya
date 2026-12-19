# Android JNI bridge for Aya's existing native graphics engine.
add_library(AyaMobile SHARED
  src/NativeRenderer.cpp
)

target_include_directories(AyaMobile PRIVATE
  ${ENGINE_DIR}/gfx/src
  ${ENGINE_DIR}/app/src
  ${ENGINE_DIR}/3d/src
  ${ENGINE_DIR}/core/src
)

target_compile_features(AyaMobile PRIVATE cxx_std_17)
target_link_libraries(AyaMobile PRIVATE Graphics android log EGL GLESv2)
