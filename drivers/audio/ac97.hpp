#ifndef KIX_AC97_HPP
#define KIX_AC97_HPP
#include "types.hpp"
void ac97_init();
bool ac97_ready();
bool ac97_play_pcm(u32 owner,const u8* samples,u32 byte_count,u32 sample_rate,u32 channels);
void ac97_stop(u32 owner);
#endif
