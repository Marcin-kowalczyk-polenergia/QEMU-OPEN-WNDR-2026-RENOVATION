/* SPDX-License-Identifier: LGPL-2.1-only
 * WNDR wired restoration, 28 December 2026.
 * New floating-point predicates for the uClibc 0.9.29 MIPS ABI.
 * Use the IEEE binary32 and binary64 ordering of unsigned magnitudes.
 * This module performs no floating-point arithmetic, even on NaN inputs.
 * Distributed without warranty. See the accompanying COPYING.LIB.
 */
#include <math.h>
#include <stdint.h>
#include <float.h>

#if FLT_RADIX != 2 || FLT_MANT_DIG != 24 || DBL_MANT_DIG != 53 || \
    FLT_MAX_EXP != 128 || DBL_MAX_EXP != 1024
#error This profile requires IEEE binary32 and binary64.
#endif

typedef char require_sizes[sizeof(double) == 8 && sizeof(float) == 4 ? 1 : -1];

static inline uint32_t bits32(float value)
{
    uint32_t word;
    __builtin_memcpy(&word, &value, sizeof word);
    return word;
}

static inline uint64_t bits64(double value)
{
    uint64_t word;
    __builtin_memcpy(&word, &value, sizeof word);
    return word;
}

/* Within a sign half, positive magnitudes start at zero, cross the
 * least normal value and end at infinity followed by NaN encodings. */
static inline int category(uint64_t magnitude, uint64_t lowest, uint64_t inf)
{
    if (magnitude < lowest)
        return magnitude ? FP_SUBNORMAL : FP_ZERO;
    if (magnitude < inf)
        return FP_NORMAL;
    return magnitude == inf ? FP_INFINITE : FP_NAN;
}

libm_hidden_proto(__fpclassify)
libm_hidden_proto(__fpclassifyf)
libm_hidden_proto(__signbit)
libm_hidden_proto(__signbitf)
libm_hidden_proto(__isnan)

int __fpclassify(double x)
{
    return category(bits64(x) & UINT64_C(0x7fffffffffffffff),
                    UINT64_C(1) << 52, UINT64_C(2047) << 52);
}
libm_hidden_def(__fpclassify)

int __fpclassifyf(float x)
{
    return category(bits32(x) & UINT32_C(0x7fffffff),
                    UINT32_C(1) << 23, UINT32_C(255) << 23);
}
libm_hidden_def(__fpclassifyf)

int __signbit(double x) { return bits64(x) >> 63; }
libm_hidden_def(__signbit)
int __signbitf(float x) { return bits32(x) >> 31; }
libm_hidden_def(__signbitf)

int __isnormal(double x) { return __fpclassify(x) == FP_NORMAL; }
int __isnormalf(float x) { return __fpclassifyf(x) == FP_NORMAL; }
int __finitef(float x) { return (bits32(x) << 1) < UINT32_C(0xff000000); }
strong_alias(__finitef, finitef)

int __isnan(double x) { return __fpclassify(x) == FP_NAN; }
libm_hidden_def(__isnan)
strong_alias(__isnan, isnan)
int __isnanf(float x) { return __fpclassifyf(x) == FP_NAN; }
strong_alias(__isnanf, isnanf)

int __isinf(double x)
{
    return __fpclassify(x) == FP_INFINITE ? 1 - 2 * __signbit(x) : 0;
}
strong_alias(__isinf, isinf)
int __isinff(float x)
{
    return __fpclassifyf(x) == FP_INFINITE ? 1 - 2 * __signbitf(x) : 0;
}
strong_alias(__isinff, isinff)

