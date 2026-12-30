// The little of C's library the hand needs, for WebAssembly. The page lends the curves (web/js/neck.js).
#define lend(name) __attribute__((import_module("math"),import_name(#name))) double name(double); static inline float name##f(float v) { return (float)name(v); }
lend(sin) lend(cos) lend(tan) lend(acos) lend(atan) lend(exp) lend(exp2) lend(log)
#undef lend
__attribute__((import_module("math"),import_name("pow"))) double pow(double,double);
__attribute__((import_module("math"),import_name("hypot"))) double hypot(double,double);
__attribute__((import_module("math"),import_name("atan2"))) double atan2(double,double);
static inline float powf(float a, float b) { return (float)pow(a,b); }
static inline float hypotf(float a, float b) { return (float)hypot(a,b); }
static inline float atan2f(float a, float b) { return (float)atan2(a,b); }
static inline float sqrtf(float v) { return __builtin_sqrtf(v); }
static inline float fabsf(float v) { return __builtin_fabsf(v); }
static inline int abs(int v) { return v<0 ? -v : v; }
static inline double fabs(double v) { return __builtin_fabs(v); }
static inline float floorf(float v) { return __builtin_floorf(v); }
static inline float ceilf(float v) { return __builtin_ceilf(v); }
static inline float roundf(float v) { return v<0 ? -floorf(.5f-v) : floorf(v+.5f); }
static inline long lroundf(float v) { return (long)roundf(v); }
static inline float copysignf(float a, float b) { return __builtin_copysignf(a,b); }
static inline float fminf(float a, float b) { return a!=a ? b : b!=b ? a : a<b ? a : b; }
static inline float fmaxf(float a, float b) { return a!=a ? b : b!=b ? a : a>b ? a : b; }
static inline double fmin(double a, double b) { return a!=a ? b : b!=b ? a : a<b ? a : b; }
static inline double fmax(double a, double b) { return a!=a ? b : b!=b ? a : a>b ? a : b; }
#define isfinite(v) __builtin_isfinite(v)
#define INFINITY __builtin_inff()
#define M_PI 3.14159265358979323846264338327950288
#define M_PI_2 1.57079632679489661923132169163975144
void *memcpy(void *to, const void *from, size_t n);
void *memset(void *to, int v, size_t n);
int memcmp(const void *a, const void *b, size_t n);
void *calloc(size_t n, size_t size);
