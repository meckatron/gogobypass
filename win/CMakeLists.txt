cmake_minimum_required(VERSION 3.25)
project(ldb-bypass LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded")

add_executable(ldb-bypass WIN32
  src/main.cpp
  src/util.cpp
  src/log.cpp
  src/journal.cpp
  src/hook.cpp
  src/switcher.cpp
  src/nag.cpp
  src/modes.cpp
  src/watchdog.cpp
  src/ui.cpp
  src/shots.cpp
  src/license.cpp
  src/grab.cpp
  app.rc
)

target_compile_definitions(ldb-bypass PRIVATE
  UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX
  _WIN32_WINNT=0x0A00)

target_compile_options(ldb-bypass PRIVATE /W4 /permissive- /guard:cf /EHsc)
target_link_options(ldb-bypass PRIVATE /GUARD:CF /DYNAMICBASE /HIGHENTROPYVA /MANIFEST:NO)

target_link_libraries(ldb-bypass PRIVATE user32 gdi32 shell32 ole32 oleaut32 shlwapi psapi dwmapi version windowscodecs bcrypt uxtheme advapi32 UIAutomationCore)

# dev twin: same code, asInvoker manifest, so the window can be exercised without a UAC prompt
add_executable(ldb-bypass-user WIN32
  src/main.cpp src/util.cpp src/log.cpp src/journal.cpp src/hook.cpp
  src/switcher.cpp src/nag.cpp src/modes.cpp src/watchdog.cpp src/ui.cpp src/shots.cpp src/license.cpp src/grab.cpp app.rc)
target_compile_definitions(ldb-bypass-user PRIVATE
  UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX _WIN32_WINNT=0x0A00 USER_MANIFEST)
target_compile_options(ldb-bypass-user PRIVATE /W4 /permissive- /guard:cf /EHsc)
target_link_options(ldb-bypass-user PRIVATE /GUARD:CF /DYNAMICBASE /HIGHENTROPYVA /MANIFEST:NO)
target_link_libraries(ldb-bypass-user PRIVATE user32 gdi32 shell32 ole32 oleaut32 shlwapi psapi dwmapi version windowscodecs bcrypt uxtheme advapi32 UIAutomationCore)

# in-process payload: makes the browser keep believing it is foreground while we switch
add_library(tight SHARED inject/tight.cpp)
target_compile_definitions(tight PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX _WIN32_WINNT=0x0A00)
target_compile_options(tight PRIVATE /W4 /EHsc /guard:cf)
target_link_options(tight PRIVATE /GUARD:CF /DYNAMICBASE)
target_link_libraries(tight PRIVATE user32)
set_target_properties(tight PROPERTIES PREFIX "" OUTPUT_NAME "tight")
