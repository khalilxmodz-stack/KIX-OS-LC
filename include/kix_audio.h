#ifndef KIX_AUDIO_H
#define KIX_AUDIO_H
#include "kix_program.h"
typedef struct KixAudioNote { unsigned int frequency,ticks; } KixAudioNote;
static inline int kixaudio_play_tone(const KixProgramAPI* api,unsigned int hz,unsigned int ticks){
 if(!api||!api->speaker_tone||!api->sleep||hz<80u||hz>4000u||!ticks||ticks>300u)return -1;
 if(api->speaker_tone(hz,ticks)!=0)return -1;
 api->sleep(ticks);(void)api->speaker_tone(0u,0u);return 0;
}
static inline int kixaudio_play_effect(const KixProgramAPI* api,unsigned int id){
 static const KixAudioNote coin[]={{988,3},{1318,6}},jump[]={{440,3},{659,3},{880,4}};
 static const KixAudioNote laser[]={{1500,2},{980,3},{620,4}},alarm[]={{880,4},{0,2},{880,4},{0,2},{880,4}};
 static const KixAudioNote power[]={{523,3},{659,3},{784,4},{1046,7}},win[]={{523,3},{659,3},{784,3},{1046,8}};
 static const KixAudioNote lose[]={{784,4},{659,4},{523,6},{392,9}};
 const KixAudioNote* p=0;unsigned int n=0;
 if(!api||!api->speaker_tone||!api->sleep)return -1;
 switch(id){case 1:p=coin;n=sizeof(coin)/sizeof(coin[0]);break;case 2:p=jump;n=sizeof(jump)/sizeof(jump[0]);break;case 3:p=laser;n=sizeof(laser)/sizeof(laser[0]);break;case 4:p=alarm;n=sizeof(alarm)/sizeof(alarm[0]);break;case 5:p=power;n=sizeof(power)/sizeof(power[0]);break;case 6:p=win;n=sizeof(win)/sizeof(win[0]);break;case 7:p=lose;n=sizeof(lose)/sizeof(lose[0]);break;default:return -1;}
 for(unsigned int i=0;i<n;++i){if(p[i].frequency){if(api->speaker_tone(p[i].frequency,p[i].ticks)!=0){(void)api->speaker_tone(0u,0u);return -1;}api->sleep(p[i].ticks);}else api->sleep(p[i].ticks);(void)api->speaker_tone(0u,0u);}
 return 0;
}
#endif
