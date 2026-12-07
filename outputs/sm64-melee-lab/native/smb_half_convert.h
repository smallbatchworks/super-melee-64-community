/* Exact half-float widening; CPU dispatch keeps older x64 processors usable. */
#ifndef SMB_HALF_CONVERT_H
#define SMB_HALF_CONVERT_H
#include <cstddef>
#include <cstdlib>
#if defined(_WIN32) && defined(__x86_64__) && defined(__GNUC__)
#include <immintrin.h>
__attribute__((target("avx,f16c")))
static void smb_half_to_float_fast(const _Float16* src,float* dst,std::size_t count) {
    std::size_t i=0;
    for(;i+8<=count;i+=8) {
        __m128i halves=_mm_loadu_si128(reinterpret_cast<const __m128i*>(src+i));
        _mm256_storeu_ps(dst+i,_mm256_cvtph_ps(halves));
    }
    for(;i<count;++i)dst[i]=float(src[i]);
}
#endif
static void smb_half_to_float(const _Float16* src,float* dst,std::size_t count) {
#if defined(_WIN32) && defined(__x86_64__) && defined(__GNUC__)
    static const bool fast=__builtin_cpu_supports("f16c") && __builtin_cpu_supports("avx") && !std::getenv("SMB_GPU_SCALAR_HALF");
    if(fast){smb_half_to_float_fast(src,dst,count);return;}
#endif
    for(std::size_t i=0;i<count;++i)dst[i]=float(src[i]);
}
#endif
