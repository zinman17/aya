# Aya Android port

This branch now contains an Android-native host for Aya's existing game and
rendering systems. It is still an early port: it has not yet passed an Android
NDK build or a physical-device test, and no installable APK is available yet.

## Implemented in the Android branch

- Android Gradle application scaffold targeting `arm64-v8a`.
- Java Activity with SurfaceView lifecycle management.
- JNI creates Aya's existing `ViewBase` / `RenderView` OpenGL scene renderer
  using the Android `ANativeWindow` and Aya's EGL/OpenGL ES backend.
- The Android frame callback runs Aya's normal render preparation and scene
  rendering path rather than only clearing the screen.
- Native `SecurePlayerGame` and DataModel initialization, with
  `SerializerV2` loading for binary `.rbxl` and XML `.rbxlx` place files.
- Android Storage Access Framework file picker and incoming `ACTION_VIEW`
  file handling; selected content is copied into app cache before JNI loading.
- One-finger camera pan and two-finger pinch zoom routed to Aya's Workspace
  camera, plus touch-enabled UserInputService.
- Native view, window, DataModel, and game shutdown handling.
- Android CMake imports the repository's Android FMOD shared library and
  disables desktop-only CEF, voice capture, Discord RPC, and desktop vcpkg
  dependencies.
- GitHub Actions workflow to attempt an arm64 debug APK build and publish the
  APK as a workflow artifact if the build succeeds.

## Remaining before a playable release

1. Run the new Android CI build, fix any NDK/vcpkg/compiler/linker errors, and
   verify the FMOD library matches the `arm64-v8a` ABI.
2. Test actual place files on a physical Android device, including large files,
   malformed files, lifecycle interruptions, and graphics-device recreation.
3. Verify the game scene renders correctly and optimize frame time, memory,
   texture/mesh asset loading, and thermal behavior on mobile hardware.
4. Add audio playback, secure account/session sign-in, and network-game join
   flows; the current place-file path is local/offline only.
5. Package, sign, and test a release APK.

## Build workflow

The workflow is in `.github/workflows/android.yml`. It installs the current Android SDK packages directly (without the retired `tools` package) and installs vcpkg dependencies into the CMake search path. It runs on pushes to
`android-port` affecting engine/mobile build files and can also be started
manually from the GitHub Actions tab. A successful run publishes
`aya-android-arm64-debug` as an artifact.

## Important limitations

The Android renderer now uses Aya's real RenderView pipeline, but this code
has not been compiled or run yet. The build workflow is a build attempt, not
proof that an APK exists. No build result or playable-device test is claimed
until CI and device testing succeed.
