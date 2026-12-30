// The thin native edge of Blunder's sound: microphone in, speaker out, 48 kHz mono float.
// Core Audio calls back on its own threads, so samples cross through single-producer,
// single-consumer rings. Everything that understands sound is in Blood.
#import <AppKit/AppKit.h>
#import <CoreAudio/CoreAudio.h>
#import <CoreAudio/HostTime.h>
#import <AVFoundation/AVFoundation.h>
#import <AudioToolbox/AudioToolbox.h>
#include <math.h>
#include <stdatomic.h>
#include <stdint.h>
#include <string.h>

#define RATE 48000.0
#define CAP (1u << 18) // 5.4 s
#define MASK (CAP - 1)
#define BUFS 3
#define IN_FRAMES 512
#define OUT_FRAMES 512

typedef struct {
    float data[CAP];
    _Atomic uint64_t head, tail; // head: next write, tail: next read
} Ring;

static Ring g_in, g_out, g_club;
// Host time in seconds corresponding to microphone sample zero.
static _Atomic double g_origin;
static AudioQueueRef g_inq, g_outq;
static _Atomic int g_access = -1; // -1 not asked, 0 waiting, 1 denied, 2 granted
static _Atomic uint64_t g_drop_to; // output samples before this position are skipped

static uint64_t ring_write(Ring *r, const float *src, uint64_t n) {
    uint64_t h = atomic_load_explicit(&r->head, memory_order_relaxed);
    uint64_t t = atomic_load_explicit(&r->tail, memory_order_acquire);
    uint64_t room = CAP - (h - t);
    if (n > room) n = room;
    for (uint64_t i = 0; i < n; i++) r->data[(h + i) & MASK] = src[i];
    atomic_store_explicit(&r->head, h + n, memory_order_release);
    return n;
}

static uint64_t ring_read(Ring *r, float *dst, uint64_t n) {
    uint64_t t = atomic_load_explicit(&r->tail, memory_order_relaxed);
    uint64_t have = atomic_load_explicit(&r->head, memory_order_acquire) - t;
    if (n > have) n = have;
    for (uint64_t i = 0; i < n; i++) dst[i] = r->data[(t + i) & MASK];
    atomic_store_explicit(&r->tail, t + n, memory_order_release);
    return n;
}

// The club next door: where its loudness is going. It takes 1.4 s to come in and 0.3 s to leave.
static _Atomic float g_club_to;
static float g_club_now; // only touched by on_output

// Things that are touched. Each has a place of its own, so they never wait for each other or for the music.
#define TOUCHES 6
#define TOUCH_CAP 96000 // 2 s
typedef struct {
    float data[TOUCH_CAP];
    uint32_t len, at;
    _Atomic int ready; // 1: on_output plays it, 0: free
} Touch;
static Touch g_touch[TOUCHES];

static void add_club(float *dst) {
    float to = atomic_load_explicit(&g_club_to, memory_order_relaxed);
    if (to <= 0 && g_club_now <= 0) {
        // Out of the room. What was ready belongs to a moment that has passed.
        atomic_store_explicit(&g_club.tail, atomic_load_explicit(&g_club.head, memory_order_acquire), memory_order_release);
        return;
    }
    float some[OUT_FRAMES];
    uint64_t n = ring_read(&g_club, some, OUT_FRAMES);
    for (uint64_t i = 0; i < OUT_FRAMES; i++) {
        if (g_club_now < to) g_club_now = fminf(to, g_club_now + 1.f / (1.4f * RATE));
        else if (g_club_now > to) g_club_now = fmaxf(to, g_club_now - 1.f / (0.3f * RATE));
        if (i < n) dst[i] += some[i] * g_club_now * g_club_now;
    }
}

static void add_touches(float *dst) {
    for (int k = 0; k < TOUCHES; k++) {
        Touch *t = &g_touch[k];
        if (!atomic_load_explicit(&t->ready, memory_order_acquire)) continue;
        for (int i = 0; i < OUT_FRAMES && t->at < t->len; i++) dst[i] += t->data[t->at++];
        if (t->at >= t->len) atomic_store_explicit(&t->ready, 0, memory_order_release);
    }
}

static AudioStreamBasicDescription mono_float(void) {
    AudioStreamBasicDescription f = {0};
    f.mSampleRate = RATE;
    f.mFormatID = kAudioFormatLinearPCM;
    f.mFormatFlags = kAudioFormatFlagIsFloat | kAudioFormatFlagIsPacked;
    f.mBitsPerChannel = 32;
    f.mChannelsPerFrame = 1;
    f.mFramesPerPacket = 1;
    f.mBytesPerFrame = f.mBytesPerPacket = 4;
    return f;
}

static void on_input(void *ctx, AudioQueueRef q, AudioQueueBufferRef b, const AudioTimeStamp *t,
                     UInt32 np, const AudioStreamPacketDescription *pd) {
    (void)ctx; (void)np; (void)pd;
    if (t && (t->mFlags & kAudioTimeStampHostTimeValid)) {
        double seconds = AudioConvertHostTimeToNanos(t->mHostTime) * 1e-9;
        atomic_store(&g_origin, seconds - atomic_load(&g_in.head) / RATE);
    } else atomic_store(&g_origin, 0);
    ring_write(&g_in, (const float *)b->mAudioData, b->mAudioDataByteSize / 4);
    AudioQueueEnqueueBuffer(q, b, 0, NULL);
}

static void on_output(void *ctx, AudioQueueRef q, AudioQueueBufferRef b) {
    (void)ctx;
    uint64_t skip = atomic_load_explicit(&g_drop_to, memory_order_acquire);
    uint64_t t = atomic_load_explicit(&g_out.tail, memory_order_relaxed);
    if (skip > t) atomic_store_explicit(&g_out.tail, skip, memory_order_release);
    float *dst = (float *)b->mAudioData;
    uint64_t n = ring_read(&g_out, dst, OUT_FRAMES);
    memset(dst + n, 0, (OUT_FRAMES - n) * 4);
    add_club(dst);
    add_touches(dst);
    b->mAudioDataByteSize = OUT_FRAMES * 4;
    AudioQueueEnqueueBuffer(q, b, 0, NULL);
}

// Keep device preferences local to Blunder. An absent UID follows the system input.
static NSString *const InputUID = @"BlunderInputUID";
static NSString *const MicMuted = @"BlunderMicMuted";

static void stop_input(void) {
    if (g_inq) AudioQueueDispose(g_inq, true);
    g_inq = NULL;
    // The producer has stopped. Never deliver old samples after switching or unmuting.
    atomic_store(&g_in.tail, atomic_load(&g_in.head));
}

static NSString *device_string(AudioDeviceID device, AudioObjectPropertySelector key) {
    AudioObjectPropertyAddress addr = {key, kAudioObjectPropertyScopeGlobal, kAudioObjectPropertyElementMain};
    CFStringRef value = NULL;
    UInt32 size = sizeof(value);
    if (AudioObjectGetPropertyData(device, &addr, 0, NULL, &size, &value) != noErr) return nil;
    return CFBridgingRelease(value);
}

@interface BlunderInputPicker : NSObject
@property(copy) NSString *choice;
@end

@implementation BlunderInputPicker
- (void)choose:(NSMenuItem *)item { self.choice = item.representedObject; }
@end

// Called on the window thread. Cancelling leaves capture and any take untouched.
int32_t blunder_pick_input(void) {
    NSUserDefaults *prefs = NSUserDefaults.standardUserDefaults;
    NSString *selected = [prefs stringForKey:InputUID] ?: @"";
    NSMenu *menu = [[NSMenu alloc] initWithTitle:@"Microphone"];
    BlunderInputPicker *picker = [BlunderInputPicker new];
    void (^add)(NSString *, NSString *) = ^(NSString *name, NSString *uid) {
        NSMenuItem *item = [menu addItemWithTitle:name action:@selector(choose:) keyEquivalent:@""];
        item.target = picker;
        item.representedObject = uid;
        item.state = [selected isEqualToString:uid] ? NSControlStateValueOn : NSControlStateValueOff;
    };
    add(@"System Default", @"");
    [menu addItem:NSMenuItem.separatorItem];
    AudioObjectPropertyAddress devices = {kAudioHardwarePropertyDevices, kAudioObjectPropertyScopeGlobal, kAudioObjectPropertyElementMain};
    AudioObjectPropertyAddress streams = {kAudioDevicePropertyStreams, kAudioDevicePropertyScopeInput, kAudioObjectPropertyElementMain};
    UInt32 size = 0;
    AudioObjectID system = kAudioObjectSystemObject;
    if (AudioObjectGetPropertyDataSize(system, &devices, 0, NULL, &size) == noErr && size) {
        NSMutableData *data = [NSMutableData dataWithLength:size];
        AudioDeviceID *ids = data.mutableBytes;
        if (AudioObjectGetPropertyData(system, &devices, 0, NULL, &size, ids) == noErr) {
            for (UInt32 i = 0; i < size / sizeof(*ids); i++) {
                UInt32 bytes = 0;
                if (AudioObjectGetPropertyDataSize(ids[i], &streams, 0, NULL, &bytes) != noErr || !bytes) continue;
                NSString *uid = device_string(ids[i], kAudioDevicePropertyDeviceUID);
                NSString *name = device_string(ids[i], kAudioObjectPropertyName);
                if (uid.length && name.length) add(name, uid);
            }
        }
    }
    [menu popUpMenuPositioningItem:nil atLocation:NSEvent.mouseLocation inView:nil];
    if (!picker.choice || [selected isEqualToString:picker.choice]) return 0;
    stop_input();
    if (picker.choice.length) [prefs setObject:picker.choice forKey:InputUID];
    else [prefs removeObjectForKey:InputUID];
    return 1;
}

void blunder_set_muted(int32_t muted) {
    if (muted) stop_input();
    [NSUserDefaults.standardUserDefaults setBool:muted != 0 forKey:MicMuted];
}

static int start_input(void) {
    if (g_inq) {
        UInt32 running = 0, size = sizeof(running);
        if (AudioQueueGetProperty(g_inq, kAudioQueueProperty_IsRunning, &running, &size) == noErr && running) return 1;
        stop_input();
        return 0;
    }
    AudioStreamBasicDescription f = mono_float();
    if (AudioQueueNewInput(&f, on_input, NULL, NULL, NULL, 0, &g_inq) != noErr) { g_inq = NULL; return 0; }
    CFStringRef uid = (__bridge CFStringRef)[NSUserDefaults.standardUserDefaults stringForKey:InputUID];
    if (uid && AudioQueueSetProperty(g_inq, kAudioQueueProperty_CurrentDevice, &uid, sizeof(uid)) != noErr) goto fail;
    for (int i = 0; i < BUFS; i++) {
        AudioQueueBufferRef b;
        if (AudioQueueAllocateBuffer(g_inq, IN_FRAMES * 4, &b) != noErr) goto fail;
        if (AudioQueueEnqueueBuffer(g_inq, b, 0, NULL) != noErr) goto fail;
    }
    if (AudioQueueStart(g_inq, NULL) == noErr) return 1;
fail:
    stop_input();
    return 0;
}

// Nobody is playing. The microphone is closed, so the Mac's orange light goes out as well.
void blunder_stop_listening(void) { if (g_inq) stop_input(); }

static int start_output(void) {
    if (g_outq) return 1;
    AudioStreamBasicDescription f = mono_float();
    if (AudioQueueNewOutput(&f, on_output, NULL, NULL, NULL, 0, &g_outq) != noErr) { g_outq = NULL; return 0; }
    for (int i = 0; i < BUFS; i++) {
        AudioQueueBufferRef b;
        if (AudioQueueAllocateBuffer(g_outq, OUT_FRAMES * 4, &b) != noErr) goto fail;
        on_output(NULL, g_outq, b);
    }
    if (AudioQueueStart(g_outq, NULL) == noErr) return 1;
fail:
    AudioQueueDispose(g_outq, true);
    g_outq = NULL;
    return 0;
}

// Asks for the microphone (macOS shows its own prompt the first time) and starts listening once
// allowed. Call it again to learn the answer: 0 waiting, 1 denied, 2 listening, 3 unavailable, 4 muted.
int32_t blunder_listen(void) {
    if ([NSUserDefaults.standardUserDefaults boolForKey:MicMuted]) return 4;
    AVAuthorizationStatus s = [AVCaptureDevice authorizationStatusForMediaType:AVMediaTypeAudio];
    if (s == AVAuthorizationStatusAuthorized) return start_input() ? 2 : 3;
    if (g_inq) stop_input();
    if (s != AVAuthorizationStatusNotDetermined) return 1;
    int expected = -1;
    if (atomic_compare_exchange_strong(&g_access, &expected, 0)) {
        [AVCaptureDevice requestAccessForMediaType:AVMediaTypeAudio completionHandler:^(BOOL ok) {
            atomic_store(&g_access, ok ? 2 : 1);
        }];
    }
    return 0;
}

// Fills `out` with new microphone samples and returns how many there were.
uint64_t blunder_heard(float *out, size_t cap) { return ring_read(&g_in, out, cap); }

// Queues sound for the speaker and returns how many samples fit.
uint64_t blunder_say(const float *samples, size_t n) {
    return start_output() ? ring_write(&g_out, samples, n) : 0;
}

// How many queued samples haven't played yet.
uint64_t blunder_unsaid(void) {
    uint64_t h = atomic_load(&g_out.head), t = atomic_load(&g_out.tail), d = atomic_load(&g_drop_to);
    if (d > t) t = d;
    return h - t;
}

// Drops all queued sound.
void blunder_hush(void) { atomic_store(&g_drop_to, atomic_load(&g_out.head)); }

// Something in the room is touched. When everything is taken, this one isn't heard.
void blunder_touch(const float *samples, size_t n) {
    if (!start_output()) return;
    for (int k = 0; k < TOUCHES; k++) {
        Touch *t = &g_touch[k];
        if (atomic_load_explicit(&t->ready, memory_order_acquire)) continue;
        t->len = (uint32_t)(n < TOUCH_CAP ? n : TOUCH_CAP);
        t->at = 0;
        memcpy(t->data, samples, t->len * 4);
        atomic_store_explicit(&t->ready, 1, memory_order_release);
        return;
    }
}

// "Play user interface sound effects" in System Settings. On, unless somebody turned it off.
int32_t blunder_wants_touch(void) {
    NSNumber *on = [NSUserDefaults.standardUserDefaults objectForKey:@"com.apple.sound.uiaudio.enabled"];
    return !on || on.boolValue;
}

int32_t blunder_in_front(void) { return NSApp.isActive; }

uint64_t blunder_club_say(const float *samples, size_t n) {
    return start_output() ? ring_write(&g_club, samples, n) : 0;
}

uint64_t blunder_club_unsaid(void) { return atomic_load(&g_club.head) - atomic_load(&g_club.tail); }

void blunder_club_level(float level) { atomic_store(&g_club_to, level); }

// How old the last delivered sample is, plus an estimate of speaker lead.
// AudioQueue has BUFS buffers in flight, one of them partly played.
float blunder_timing_delay(void) {
    double now = AudioConvertHostTimeToNanos(AudioGetCurrentHostTime()) * 1e-9;
    double age = now - atomic_load(&g_origin) - atomic_load(&g_in.tail) / RATE;
    if (age < 0 || age > 0.5) age = IN_FRAMES / RATE;
    double ahead = g_outq ? (blunder_unsaid() + (BUFS - 0.5) * OUT_FRAMES) / RATE : 0;
    return (float)(age + ahead);
}
