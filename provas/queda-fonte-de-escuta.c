#include <obs.h>
#include <stdio.h>
#include <unistd.h>
#include <string.h>
#include <util/platform.h>
#include <obs-nix-platform.h>
#include <X11/Xlib.h>
static const char *nm(void *x){return "tom";} static void *cr(obs_data_t *s, obs_source_t *o){return o;} static void de(void *d){}
static struct obs_source_info in={.id="tom",.type=OBS_SOURCE_TYPE_INPUT,.output_flags=OBS_SOURCE_AUDIO,.get_name=nm,.create=cr,.destroy=de};
int main(void){ setvbuf(stdout,0,_IONBF,0); obs_set_nix_platform(OBS_NIX_PLATFORM_X11_EGL); obs_set_nix_platform_display(XOpenDisplay(0)); if(!obs_startup("pt-BR",0,0)) return 3; obs_add_data_path("/tmp/w/libobs/data/"); struct obs_video_info v={0}; v.graphics_module="/tmp/b/out/libobs-opengl/libobs-opengl.so"; v.fps_num=30; v.fps_den=1; v.base_width=v.output_width=640; v.base_height=v.output_height=360; v.output_format=VIDEO_FORMAT_NV12; printf("video %d\n",obs_reset_video(&v)); struct obs_audio_info a={48000,SPEAKERS_STEREO}; if(!obs_reset_audio(&a)) printf("som?\n"); obs_register_source(&in);
 obs_source_t *som=obs_source_create("tom","som",0,0); obs_set_output_source(1,som); int viva=0;
 for(int k=0;k<200;k++){ obs_source_t *cap=obs_source_create_private("tom","audio do PC",0); if(k%2) { obs_set_output_source(2,cap);} calldata_t cd={0}; calldata_set_ptr(&cd,"source",cap); signal_handler_signal(obs_get_signal_handler(),"deduplication_changed",&cd); calldata_free(&cd);
  if(k%3) os_sleep_ms(k%60); if(k%2) obs_set_output_source(2,0); obs_source_release(cap); if(k%5==0) os_sleep_ms(50); viva++; }
 os_sleep_ms(300); printf("PASSOU %d voltas\n",viva); obs_set_output_source(1,0); obs_source_release(som); obs_shutdown(); printf("vazamentos %ld\n",bnum_allocs()); return 0; }
