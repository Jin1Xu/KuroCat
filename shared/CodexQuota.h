#pragma once

#ifdef __cplusplus
extern "C" {
#endif

void kurocat_quota_start(const char* preferredExecutable);
void kurocat_quota_stop(void);
typedef struct {
    int remaining;  // -1 unavailable, -2 loading
    unsigned int rgb;
    char title[32];
    char value[8];
} KuroQuotaDial;

typedef struct {
    int count;
    KuroQuotaDial dials[2];
} KuroQuotaBadge;

typedef struct { double x, y; } KuroQuotaPoint;

enum { KuroQuotaCellWidth = 100, KuroQuotaHeight = 36 };
KuroQuotaBadge kurocat_quota_badge(void);
KuroQuotaPoint kurocat_quota_origin(double headX, double headY, double headScale, double earSize,
                                    double lie, int flipped, double rotation, double topInset, int count);

#ifdef __cplusplus
}
#endif
