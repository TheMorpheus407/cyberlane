/* musl's data headers (exp_data.h, log_data.h, log2_data.h, pow_data.h) include <features.h> for the `hidden`
 * attribute, which native/third_party/CMakeLists.txt defines away. Linux's C library has the header; Windows' has
 * none, so this empty one stands in there (its directory is on the include path only on Windows). */
#ifndef CL_WINDOWS_FEATURES_H
#define CL_WINDOWS_FEATURES_H
#endif
