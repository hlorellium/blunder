// Runs Spotify's Basic Pitch (see models/README.md) on one strum through Core ML.
// Supports both synchronous calls (for offline --bench / Check) and non-blocking serial-queue
// calls (for the live 60 Hz UI loop).
#import <CoreML/CoreML.h>
#import <Foundation/Foundation.h>
#include <dispatch/dispatch.h>
#include <math.h>
#include <os/lock.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#define IN_RATE 48000.0
#define NET_RATE 22050.0
#define NET_IN 43844   // samples the network takes, just under 2 s
#define NET_FRAMES 172 // and the moments it answers for, one every NET_HOP samples
#define NET_HOP 256
#define NET_LOWEST 21  // MIDI note of its first output
#define LEAD 5512      // silence before the strum
#define TAIL 12        // the last 140 ms decide
#define MAX_NOTES 88

static MLModel *g_model;
// 0 = idle, 1 = loading, 2 = ready, -1 = unavailable
static _Atomic int g_state = 0;

static _Atomic uint64_t g_want_token = 0;
static _Atomic uint64_t g_done_token = 0;
static int g_done_ok = 0;
static size_t g_done_count = 0;
static float g_done_out[MAX_NOTES];
static os_unfair_lock g_lock = OS_UNFAIR_LOCK_INIT;

static dispatch_queue_t net_queue(void) {
    static dispatch_queue_t q;
    static dispatch_once_t once;
    dispatch_once(&once, ^{
        dispatch_queue_attr_t attr = dispatch_queue_attr_make_with_qos_class(DISPATCH_QUEUE_SERIAL, QOS_CLASS_USER_INITIATED, 0);
        q = dispatch_queue_create("blunder.network", attr);
    });
    return q;
}

static NSURL *compiled_url(void) {
    NSURL *u = [NSBundle.mainBundle URLForResource:@"nmp" withExtension:@"mlmodelc"];
    if (u && [u checkResourceIsReachableAndReturnError:nil]) return u;
    NSURL *local = [NSURL fileURLWithPath:@"models/nmp.mlmodelc"];
    return [local checkResourceIsReachableAndReturnError:nil] ? local : nil;
}

static NSURL *package_url(void) {
    NSURL *u = [NSBundle.mainBundle URLForResource:@"nmp" withExtension:@"mlpackage"];
    if (u && [u checkResourceIsReachableAndReturnError:nil]) return u;
    NSURL *local = [NSURL fileURLWithPath:@"models/nmp.mlpackage"];
    return [local checkResourceIsReachableAndReturnError:nil] ? local : nil;
}

static void load_model_sync(void) {
    static dispatch_once_t once;
    dispatch_once(&once, ^{
        @autoreleasepool {
            MLModelConfiguration *how = [MLModelConfiguration new];
            how.computeUnits = MLComputeUnitsCPUOnly; // small enough that waking the GPU costs more
            NSURL *precompiled = compiled_url();
            if (precompiled) {
                g_model = [MLModel modelWithContentsOfURL:precompiled configuration:how error:nil];
            } else {
                NSURL *at = package_url();
                if (at) {
                    NSURL *built = [MLModel compileModelAtURL:at error:nil];
                    if (built) {
                        g_model = [MLModel modelWithContentsOfURL:built configuration:how error:nil];
                        [NSFileManager.defaultManager removeItemAtURL:built error:nil];
                    }
                }
            }
            atomic_store(&g_state, g_model ? 2 : -1);
        }
    });
}

// Begins loading the model on the background queue without blocking startup.
void blunder_network_warm(void) {
    int expected = 0;
    if (atomic_compare_exchange_strong(&g_state, &expected, 1)) {
        dispatch_async(net_queue(), ^{ load_model_sync(); });
    }
}

// 1 if ready, 0 if still loading, -1 if unavailable.
int32_t blunder_network_status(void) {
    int s = atomic_load(&g_state);
    if (s == 2) return 1;
    if (s == -1) return -1;
    return 0;
}

// Loads the network synchronously if needed. Returns 1 if ready, 0 otherwise.
int32_t blunder_network_ready(void) {
    load_model_sync();
    return g_model ? 1 : 0;
}

// Resamples `in` with a windowed sinc cut at 10 kHz, and leaves silence around it.
// 48000 / 22050 = 320 / 147 exact rational ratio -> 147 polyphase 50-tap kernels (bit-accurate to ~1 ULP, ~15x faster).
static float g_sinc_lut[147][50];
static void init_sinc_lut(void) {
    static dispatch_once_t once;
    dispatch_once(&once, ^{
        const double cut = 10000.0 / IN_RATE;
        for (int ph = 0; ph < 147; ph++) {
            double frac = (double)((ph * 320) % 147) / 147.0;
            for (int t = 0; t < 50; t++) {
                double d = (t - 24) - frac;
                double window = 0.5 + 0.5 * cos(M_PI * d / 26.0);
                g_sinc_lut[ph][t] = (float)(window * (fabs(d) < 1e-9 ? 2 * cut : sin(2 * M_PI * cut * d) / (M_PI * d)));
            }
        }
    });
}

static void resample(const float *in, size_t n, float *out) {
    init_sinc_lut();
    memset(out, 0, NET_IN * sizeof(float));
    int ph = 0;
    long num = 0;
    for (int i = LEAD; i < NET_IN; i++) {
        long mid = num / 147;
        if (mid >= (long)n) break;
        const float *w = g_sinc_lut[ph];
        long k0 = mid - 24;
        long lo = k0 < 0 ? -k0 : 0;
        long hi = (long)n - k0;
        if (hi > 50) hi = 50;
        float sum = 0.0f;
        for (long t = lo; t < hi; t++) sum += in[k0 + t] * w[t];
        out[i] = sum;
        if (++ph == 147) ph = 0;
        num += 320;
    }
}

static int run_prediction(const float *in, size_t n, int64_t lowest, float *out, size_t count) {
    if (!g_model || count == 0 || count > MAX_NOTES || lowest < NET_LOWEST || lowest - NET_LOWEST + (int64_t)count > MAX_NOTES) return 0;
    @autoreleasepool {
        MLMultiArray *x = [[MLMultiArray alloc] initWithShape:@[@1, @NET_IN, @1] dataType:MLMultiArrayDataTypeFloat32 error:nil];
        if (!x) return 0;
        resample(in, n, (float *)x.dataPointer);
        MLDictionaryFeatureProvider *given = [[MLDictionaryFeatureProvider alloc] initWithDictionary:@{@"input_2": x} error:nil];
        MLMultiArray *notes = [[g_model predictionFromFeatures:given error:nil] featureValueForName:@"Identity_1"].multiArrayValue;
        if (!notes) return 0;
        int end = (int)((LEAD + n * NET_RATE / IN_RATE) / NET_HOP);
        if (end > NET_FRAMES - 1) end = NET_FRAMES - 1;
        int start = end - TAIL + 1;
        if (start < 0) start = 0;
        int frames = end - start + 1;
        if (notes.dataType == MLMultiArrayDataTypeFloat32 && notes.strides.count >= 3) {
            const float *ptr = (const float *)notes.dataPointer;
            NSInteger s1 = notes.strides[1].integerValue;
            NSInteger s2 = notes.strides[2].integerValue;
            for (size_t m = 0; m < count; m++) {
                NSInteger col = (NSInteger)(lowest - NET_LOWEST + (int64_t)m);
                float sum = 0;
                for (int t = start; t <= end; t++) sum += ptr[t * s1 + col * s2];
                out[m] = sum / (float)frames;
            }
        } else {
            for (size_t m = 0; m < count; m++) {
                float sum = 0;
                for (int t = start; t <= end; t++) sum += [notes objectForKeyedSubscript:@[@0, @(t), @(lowest - NET_LOWEST + (int64_t)m)]].floatValue;
                out[m] = sum / (float)frames;
            }
        }
    }
    return 1;
}

// Synchronous inference for offline benchmarks and tests.
int32_t blunder_network_notes(const float *in, size_t n, int64_t lowest, float *out, size_t count) {
    if (!blunder_network_ready()) return 0;
    return run_prediction(in, n, lowest, out, count);
}

// Submits a strum for background inference. Newer tokens supersede older queued ones.
int32_t blunder_network_submit(uint64_t token, const float *in, size_t n, int64_t lowest, size_t count) {
    if (atomic_load(&g_state) == -1 || count == 0 || count > MAX_NOTES || n == 0) return 0;
    if (lowest < NET_LOWEST || lowest - NET_LOWEST + (int64_t)count > MAX_NOTES) return 0;
    float *copy = (float *)malloc(n * sizeof(float));
    if (!copy) return 0;
    memcpy(copy, in, n * sizeof(float));
    atomic_store(&g_want_token, token);
    dispatch_async(net_queue(), ^{
        if (atomic_load(&g_want_token) != token) {
            free(copy);
            return;
        }
        load_model_sync();
        float local_out[MAX_NOTES];
        int ok = run_prediction(copy, n, lowest, local_out, count);
        free(copy);
        os_unfair_lock_lock(&g_lock);
        if (atomic_load(&g_want_token) == token) {
            g_done_ok = ok;
            g_done_count = count;
            if (ok) memcpy(g_done_out, local_out, count * sizeof(float));
            atomic_store(&g_done_token, token);
        }
        os_unfair_lock_unlock(&g_lock);
    });
    return 1;
}

// Polls for the result of `token`. Returns 1 when ready (copied into `out`), 0 if pending, -1 on error.
int32_t blunder_network_poll(uint64_t token, float *out, size_t count) {
    if (atomic_load(&g_done_token) != token) return atomic_load(&g_state) == -1 ? -1 : 0;
    os_unfair_lock_lock(&g_lock);
    int32_t res = 0;
    if (atomic_load(&g_done_token) == token) {
        if (!g_done_ok) {
            res = -1;
        } else {
            size_t n = count < g_done_count ? count : g_done_count;
            memcpy(out, g_done_out, n * sizeof(float));
            res = 1;
        }
    }
    os_unfair_lock_unlock(&g_lock);
    return res;
}
