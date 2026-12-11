#pragma once
#include <cstdint>
#include <cstddef>
#include <cmath>
typedef int esp_err_t; typedef int gpio_num_t; typedef void* i2s_chan_handle_t;
#define ESP_OK 0
#define ESP_ERROR_CHECK(x) (void)(x)
#define I2S_NUM_0 0
#define I2S_ROLE_MASTER 0
#define I2S_GPIO_UNUSED -1
#define I2S_DATA_BIT_WIDTH_32BIT 32
#define I2S_SLOT_MODE_MONO 1
#define I2S_STD_SLOT_LEFT 1
struct i2s_chan_config_t{int id,role,dma_desc_num,dma_frame_num;};
#define I2S_CHANNEL_DEFAULT_CONFIG(a,b) {a,b,6,240}
struct i2s_std_clk_config_t{uint32_t sample_rate_hz;};
struct i2s_std_slot_config_t{int w; int mode; int slot_mask;};
struct i2s_std_gpio_config_t{gpio_num_t mclk,bclk,ws,dout,din; struct{bool mclk_inv,bclk_inv,ws_inv;} invert_flags;};
struct i2s_std_config_t{i2s_std_clk_config_t clk_cfg; i2s_std_slot_config_t slot_cfg; i2s_std_gpio_config_t gpio_cfg;};
#define I2S_STD_CLK_DEFAULT_CONFIG(r) {r}
#define I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(w,m) {w,m,0}
inline esp_err_t i2s_new_channel(i2s_chan_config_t*,void*,i2s_chan_handle_t*){return 0;}
inline esp_err_t i2s_channel_init_std_mode(i2s_chan_handle_t,i2s_std_config_t*){return 0;}
inline esp_err_t i2s_channel_enable(i2s_chan_handle_t){return 0;}
extern float simHz; extern uint32_t simMs; extern float simChord[8]; extern int simChordN;
inline esp_err_t i2s_channel_read(i2s_chan_handle_t,void* buf,size_t size,size_t* got,uint32_t){
  static double ph=0, cph[8]={0}; int32_t* b=(int32_t*)buf; size_t n=size/4;
  for(size_t i=0;i<n;i++){ double v=0; if(simHz>0){ ph+=2*M_PI*simHz/16000; v=0.02*(sin(ph)+0.5*sin(2*ph)+0.3*sin(3*ph)); }
    for(int c=0;c<simChordN;c++){ cph[c]+=2*M_PI*simChord[c]/16000; for(int h=1;h<=5;h++) if(simChord[c]*h<7800) v+=0.008/h*sin(h*cph[c]); }
    b[i]=((int32_t)(v*8388607))<<8; }
  *got=size; simMs+= (uint32_t)(n*1000/16000); return 0; }
