# Overlays vcpkg's own community triplet of this name: the same three settings, plus Microsoft's
# escape hatch for the constexpr std::mutex constructor that came with Visual Studio 2022 17.10.
# Without it, code built with that compiler or later crashes when it locks a mutex against an
# older msvcp140.dll (Microsoft STL issue 4730), and spdlog, which vcpkg builds, locks mutexes.
set(VCPKG_TARGET_ARCHITECTURE x64)
set(VCPKG_CRT_LINKAGE dynamic)
set(VCPKG_LIBRARY_LINKAGE static)
set(VCPKG_C_FLAGS "/D_DISABLE_CONSTEXPR_MUTEX_CONSTRUCTOR")
set(VCPKG_CXX_FLAGS "/D_DISABLE_CONSTEXPR_MUTEX_CONSTRUCTOR")
