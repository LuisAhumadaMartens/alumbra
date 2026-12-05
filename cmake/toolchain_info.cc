#include <version>

static_assert(__cpp_lib_string_view >= 201803L);

#define ALUMBRA_STRINGIFY_IMPL(x) #x
#define ALUMBRA_STRINGIFY(x) ALUMBRA_STRINGIFY_IMPL(x)

#ifdef _LIBCPP_VERSION
#define ALUMBRA_STDLIB "libc++"
#define ALUMBRA_STDLIB_VERSION ALUMBRA_STRINGIFY(_LIBCPP_VERSION)
#else
#ifdef _MSVC_STL_VERSION
#define ALUMBRA_STDLIB "MSVC STL"
#define ALUMBRA_STDLIB_VERSION ALUMBRA_STRINGIFY(_MSVC_STL_VERSION)
#else
#ifdef _GLIBCXX_RELEASE
#define ALUMBRA_STDLIB "libstdc++"
#define ALUMBRA_STDLIB_VERSION ALUMBRA_STRINGIFY(_GLIBCXX_RELEASE)
#else
#define ALUMBRA_STDLIB "unknown"
#define ALUMBRA_STDLIB_VERSION "0"
#endif
#endif
#endif

#ifdef __ENVIRONMENT_OS_VERSION_MIN_REQUIRED__
#define ALUMBRA_MIN_OS \
  ALUMBRA_STRINGIFY(__ENVIRONMENT_OS_VERSION_MIN_REQUIRED__)
#else
#ifdef __ANDROID_API__
#define ALUMBRA_MIN_OS ALUMBRA_STRINGIFY(__ANDROID_API__)
#else
#define ALUMBRA_MIN_OS ""
#endif
#endif

extern const char* const kAlumbraToolchainInfo;
const char* const kAlumbraToolchainInfo =
    "ALUMBRA_TOOLCHAIN_INFO|stdlib=" ALUMBRA_STDLIB
    "|stdlib_version=" ALUMBRA_STDLIB_VERSION
    "|cplusplus=" ALUMBRA_STRINGIFY(__cplusplus) "|min_os=" ALUMBRA_MIN_OS "|";
