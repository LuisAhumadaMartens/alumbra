include("${CMAKE_CURRENT_LIST_DIR}/x64-windows.cmake")

set(VCPKG_CHAINLOAD_TOOLCHAIN_FILE
  "${CMAKE_CURRENT_LIST_DIR}/../toolchains/windows-clang-cl.cmake")
set(VCPKG_ENV_PASSTHROUGH LUX_CLANG_CL VCPKG_ROOT)
