#pragma once
#include <stdint.h>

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
    int windowMinutes;
    int64_t resetsAt;  // Unix seconds; 0 when Codex omits the reset.
} KuroQuotaDial;

typedef struct {
    int count;
    KuroQuotaDial dials[2];
} KuroQuotaBadge;

typedef struct { double x, y; } KuroQuotaPoint;

enum { KuroQuotaCellWidth = 110, KuroQuotaHeight = 38, KuroQuotaTipWidth = 222, KuroQuotaCardRows = 3 };
typedef struct {
    int candidate, visible; // One-based dial indices; zero means no hover.
    int page;
    double since, nextRefresh;
} KuroQuotaHover;
typedef struct {
    char number[16], expiry[80];
} KuroQuotaCardRow;
typedef struct {
    char heading[100], reset[96], countdown[100], cardsLabel[80], countLabel[80];
    KuroQuotaCardRow rows[KuroQuotaCardRows];
    int rowCount, height;
} KuroQuotaTip;
int kurocat_quota_hover(KuroQuotaHover* hover, KuroQuotaPoint origin, int count,
                        double mouseX, double mouseY, double monotonicSeconds);
KuroQuotaTip kurocat_quota_tip(int selected, int language, int64_t now, int page);
KuroQuotaPoint kurocat_quota_tip_origin(KuroQuotaPoint badge, int selected, int height, double topInset);
KuroQuotaBadge kurocat_quota_badge(void);
KuroQuotaPoint kurocat_quota_origin(double headX, double headY, double headScale, double earSize,
                                    double lie, int flipped, double rotation, double topInset, int count);

#ifdef __cplusplus
}
#endif
