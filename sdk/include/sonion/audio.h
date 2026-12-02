#ifndef SONION_AUDIO_H
#define SONION_AUDIO_H
#include "../usyscall.h"
static inline int sonion_audio_write(const void *pcm_48k_stereo, size_t bytes) { return sys_audio_write(pcm_48k_stereo, bytes); }
static inline int sonion_audio_info(char *name_buf, size_t max_len)            { return sys_audio_info(name_buf, max_len); }
#endif