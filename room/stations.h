// Where the eye can be in the room: one line for each place. room.c draws a picture from each, build.sh names it, and
// the app walks between them, so all of them read this list. `Station` in station.blood has the same order.
// Metres and radians, in the room's own space: x to the right, y up, z into the room.
#ifndef STATIONS
#define STATIONS
#ifndef __wasm__
#include <math.h>
#endif
typedef struct {
    const char *name;         // of its picture in native/
    float x, y, z;            // the eye
    float yaw, pitch, roll;   // turned to the right, tipped down, leaning
    float shift, lens;        // the picture slid up in its frame, and how far in it looks
    float at[3];              // what it is there to look at. `Station.about` in station.blood has the same
    float half[2];            // half the width and height of the flat thing it faces there, if that isn't the floor or a wall
} Station;
enum { AT_BOARD, AT_TABLE, AT_AMP, AT_TAPES, STATION_COUNT };
// The patch of the board's picture where the other instrument hangs on the wall, on a picture 2160 wide: left, top, width
// and height. native/wall.png is the same patch with the ukulele, for when the guitar is in the player's hands.
static const int wallPatch[4]={1620,0,280,480};
static const Station stations[STATION_COUNT]={
    // the chalkboard and the guitar. Every walk starts or ends here
    {"board",      0, 1.40f,      0,    0,       0, -.030f,  -.33f, 2.14f, {-1.1f, 1.40f, 2.54f}},
    // the club table, from straight above, for songs
    {"table",  -.58f, 1.215f, 3.22f,  .10f, 1.5708f,     0,      0, 2.14f, {-.58f, .69f, 3.22f}, {.38f, .25f}},
    // the amp, square on, for jamming
    {"amp",   1.5444f, .76f, 2.4135f, .30f,      0,      0, -1.41f, 2.14f, {1.657f, .33f, 2.902f}, {.35f, .33f}},
    // the tape recorder on the floor, for recordings
    {"tapes",  .590f, .525f, 2.505f,     0, 1.5708f,     0,      0, 2.14f, {.590f, 0, 2.505f}},
};
// How far the eye steps on its way out, of the way to what the other place is about. station.blood has the same.
#define STEP .08f
// The eye `g` of that step along. It goes straight and never turns, tilts or bobs: a room that swings round the eye makes
// people sick. In the middle of the step there is a cut to the other place, which starts SETTLES smaller and comes to rest.
#define SETTLES .045f
static inline Station step_towards(const Station *a, const Station *b, float g) {
    Station s=*a; g*=STEP;
    s.x+=(b->at[0]-a->x)*g; s.y+=(b->at[1]-a->y)*g; s.z+=(b->at[2]-a->z)*g;
    return s;
}
// The directions of a station's picture in the room: to its right, up it, and away from the eye.
static inline void axes(const Station *s, float right[3], float up[3], float away[3]) {
    float cy=cosf(s->yaw), sy=sinf(s->yaw), cp=cosf(s->pitch), sp=sinf(s->pitch);
    right[0]=cy; right[1]=0; right[2]=-sy; up[0]=sp*sy; up[1]=cp; up[2]=sp*cy; away[0]=cp*sy; away[1]=-sp; away[2]=cp*cy;
}
// The way from the eye through a point of its picture: 0 to 1 from the left, and from the top.
static inline void look_through(const Station *s, float u, float v, float d[3]) {
    float sx=(u*2-1)*1.5f, sy=1-v*2;
    float X=sx*cosf(s->roll)-sy*sinf(s->roll), Y=sx*sinf(s->roll)+sy*cosf(s->roll)+s->shift;
    float cy=cosf(s->yaw), sy_=sinf(s->yaw), cp=cosf(s->pitch), sp=sinf(s->pitch);
    float up=Y*cp-s->lens*sp, in=Y*sp+s->lens*cp;
    d[0]=X*cy+in*sy_; d[1]=up; d[2]=in*cy-X*sy_;
}
#endif
