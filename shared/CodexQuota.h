#pragma once

#ifdef __cplusplus
extern "C" {
#endif

void kurocat_quota_start(void);
void kurocat_quota_stop(void);
// A copy owned by the calling thread, valid until its next call.
const char* kurocat_quota_windows(void);

#ifdef __cplusplus
}
#endif
