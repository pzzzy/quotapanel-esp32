// SPDX-License-Identifier: GPL-3.0-only
// Offline speech and chimes for the ES8311 speaker output.
#include "alerts_audio.h"
#include <Arduino.h>
#include <Wire.h>
#include <Preferences.h>
#include <driver/i2s.h>
#include <atomic>
#include <math.h>
#include <esp32s3/rom/miniz.h>
#include "codec_es8311.h"
#include "voices.generated.h"
#include "battery_monitor.h"
#include "sign_in_alert.h"
#include "panel_policy.h"
namespace {
constexpr int kI2cSda=16,kI2cScl=15,kAmpEnable=1;
constexpr i2s_port_t kI2sPort=I2S_NUM_0;
constexpr int kDefaultVolume=100;
constexpr int kSignIn=8;
struct Alert {int type;int account;bool preview=false;Alert(int t=0,int a=0,bool p=false):type(t),account(a),preview(p){}};
struct Clip {const uint8_t* data;size_t bytes;size_t pcmBytes;};
#define CLIP(name) {voice_##name,sizeof(voice_##name),voice_##name##_pcm_bytes}
constexpr Clip accountNames[]={CLIP(primary),CLIP(secondary)};
constexpr Clip messages[]={CLIP(exhausted),CLIP(reset),CLIP(banked_used),CLIP(banked_gained),
    CLIP(warning_10),CLIP(warning_5),CLIP(battery_low),CLIP(battery_low),CLIP(sign_in)};
#undef CLIP
tinfl_decompressor* decoder;
uint16_t* speech;
std::atomic<signInAlert::State> signInState[2]{
    {signInAlert::State::Unknown},{signInAlert::State::Unknown}};
QueueHandle_t queue;
std::atomic<bool> ready{false},muted{false};
std::atomic<int> volume{kDefaultVolume};
std::atomic<uint32_t> played{0},failed{0};
bool audible(){return panel::audible(muted.load(),volume.load());}
bool initI2s() {
    i2s_config_t config = {};
    config.mode = (i2s_mode_t)(I2S_MODE_MASTER | I2S_MODE_TX);
    config.sample_rate = 22050;
    config.bits_per_sample = I2S_BITS_PER_SAMPLE_16BIT;
    config.bits_per_chan = I2S_BITS_PER_CHAN_16BIT;
    config.channel_format = I2S_CHANNEL_FMT_RIGHT_LEFT;
    config.communication_format = I2S_COMM_FORMAT_STAND_I2S;
    config.intr_alloc_flags = ESP_INTR_FLAG_LEVEL1;
    config.dma_buf_count = 8;
    config.dma_buf_len = 128;
    // S3 uses its fractional PLL clock divider; no audio APLL on this chip.
    config.use_apll = false;
    config.mclk_multiple = I2S_MCLK_MULTIPLE_256;
    config.tx_desc_auto_clear = true;
    if (i2s_driver_install(kI2sPort, &config, 0, nullptr) != ESP_OK) return false;
    i2s_pin_config_t pins = {};
    pins.mck_io_num = 4; pins.bck_io_num = 5; pins.ws_io_num = 7;
    pins.data_out_num = 8; pins.data_in_num = I2S_PIN_NO_CHANGE;
    if (i2s_set_pin(kI2sPort, &pins) != ESP_OK || i2s_zero_dma_buffer(kI2sPort) != ESP_OK) {
        i2s_driver_uninstall(kI2sPort);
        return false;
    }

    return true;
}

bool writeSamples(const int16_t* mono,size_t count) {
    int16_t stereo[256];
    for(size_t offset=0;offset<count;offset+=128) {
        if(!audible())return false;
        size_t n=min((size_t)128,count-offset);
        int level=volume.load();
        for(size_t i=0;i<n;i++)stereo[i*2]=stereo[i*2+1]=(int32_t)mono[offset+i]*level/100;
        size_t sent=0;uint32_t deadline=millis()+100;
        while(sent<n*4 && (int32_t)(deadline-millis())>0) {
            size_t written=0;
            esp_err_t e=i2s_write(kI2sPort,(uint8_t*)stereo+sent,n*4-sent,&written,pdMS_TO_TICKS(20));
            sent+=written;
            if(e!=ESP_OK)return false;
        }
        if(sent!=n*4)return false;
    }
    return true;
}
bool tone(float hz,int duration) {
    int16_t pcm[128];int total=22050*duration/1000;
    for(int offset=0;offset<total;offset+=128) {
        int count=min(128,total-offset);
        for(int i=0;i<count;i++) {
            float t=(float)(offset+i)/22050.f;
            float env=min(1.f,(float)(offset+i)/220.f)*min(1.f,(float)(total-offset-i)/500.f);
            // Soft fundamental plus a little upper partial, with click-free fades.
            pcm[i]=hz>0?10000*env*(sinf(2*M_PI*hz*t)+0.13f*sinf(4*M_PI*hz*t)):0;
        }
        if(!writeSamples(pcm,count))return false;
    }
    return true;
}
bool chime(int kind) {
    static const float notes[7][3]={{660,440,330},{523.25,659.25,783.99},{783.99,587.33,783.99},{659.25,830.61,987.77},{659.25,523.25,659.25},{523.25,392,523.25},{440,740,554}};
    for(int i=0;i<3;i++)if(!tone(notes[kind][i],kind==0?180:125)||!tone(0,45))return false;
    return tone(0,180);
}
bool unpack(const Clip& clip,uint16_t* samples) {
    tinfl_init(decoder);
    size_t input=clip.bytes,output=clip.pcmBytes;
    auto* pcm=reinterpret_cast<uint8_t*>(samples);
    if(tinfl_decompress(decoder,clip.data,&input,pcm,pcm,&output,
        TINFL_FLAG_PARSE_ZLIB_HEADER|TINFL_FLAG_USING_NON_WRAPPING_OUTPUT_BUF)!=TINFL_STATUS_DONE
        ||input!=clip.bytes||output!=clip.pcmBytes)return false;
    uint16_t sample=0;
    for(size_t i=0;i<output/sizeof(uint16_t);i++){
        sample+=samples[i];
        samples[i]=sample;
    }
    return true;
}
bool prepareSpeech() {
    size_t nameBytes=0,messageBytes=0;
    for(const auto& clip:accountNames)nameBytes=max(nameBytes,clip.pcmBytes);
    for(const auto& clip:messages)messageBytes=max(messageBytes,clip.pcmBytes);
    decoder=static_cast<tinfl_decompressor*>(ps_malloc(sizeof(tinfl_decompressor)));
    speech=static_cast<uint16_t*>(ps_malloc(nameBytes+messageBytes));
    if(!decoder||!speech)return false;
    for(const auto& clip:accountNames)if(!unpack(clip,speech))return false;
    for(const auto& clip:messages)if(!unpack(clip,speech))return false;
    return true;
}
bool nextSignInAlert(Alert& alert) {
    static uint32_t lastFailedSave=0;
    if(lastFailedSave&&millis()-lastFailedSave<10000)return false;
    // A normal poll or a mute toggle must not write flash unless a latch changes.
    static uint8_t announced=0;
    static bool loaded=false;
    if(!loaded){
        Preferences p;
        if(!p.begin("oa-display",true)){lastFailedSave=millis();return false;}
        announced=p.getUChar("reauthSpoken",0);
        loaded=true;
    }
    for(int slot=0;slot<2;slot++){
        uint8_t bit=1u<<slot;
        auto action=signInAlert::decide(signInState[slot].load(),announced&bit,audible());
        if(action==signInAlert::Action::None)continue;
        uint8_t next=action==signInAlert::Action::Announce?announced|bit:announced&~bit;
        Preferences p;
        // Commit before attempting speech, so reboot or an interrupted clip cannot replay it.
        if(!p.begin("oa-display",false)||p.putUChar("reauthSpoken",next)!=sizeof(next)){
            lastFailedSave=millis();return false;
        }
        announced=next;
        if(action==signInAlert::Action::Announce){
            alert=Alert{kSignIn,slot};
            return true;
        }
    }
    return false;
}
void worker(void*) {
    Alert alert;
    for(;;) {
        if(!nextSignInAlert(alert)&&xQueueReceive(queue,&alert,pdMS_TO_TICKS(500))!=pdTRUE)continue;
        if(!audible()||!ready.load())continue;
        bool battery=alert.type==6||alert.type==7;
        if(battery&&!alert.preview&&!batteryWarningEligible(alert.type==7))continue;
        if(alert.type==kSignIn&&signInState[alert.account].load()!=signInAlert::State::Required)continue;
        const auto& message=messages[alert.type];
        size_t nameSamples=0;
        if(!battery){
            const auto& name=accountNames[alert.account];
            if(!unpack(name,speech)){failed.fetch_add(1);continue;}
            nameSamples=name.pcmBytes/sizeof(uint16_t);
        }
        if(!unpack(message,speech+nameSamples)){failed.fetch_add(1);continue;}
        i2s_zero_dma_buffer(kI2sPort);digitalWrite(kAmpEnable,LOW);vTaskDelay(pdMS_TO_TICKS(15));
        bool ok=chime(battery?(alert.type==7?0:5):alert.type==kSignIn?6:alert.type);
        const auto* pcm=reinterpret_cast<const int16_t*>(speech);
        if(ok&&nameSamples)ok=writeSamples(pcm,nameSamples)&&tone(0,100);
        if(ok)ok=writeSamples(pcm+nameSamples,message.pcmBytes/sizeof(int16_t));
        if(ok){tone(0,80);played.fetch_add(1);}else if(audible())failed.fetch_add(1);
        vTaskDelay(pdMS_TO_TICKS(80));digitalWrite(kAmpEnable,HIGH);i2s_zero_dma_buffer(kI2sPort);
        vTaskDelay(pdMS_TO_TICKS(350));
    }
}
}
void audioBegin() {
    pinMode(kAmpEnable,OUTPUT);digitalWrite(kAmpEnable,HIGH);
    Preferences p;p.begin("oa-display",true);muted=false;volume=p.getUInt("volume",kDefaultVolume);p.end();
    // Verify every clip on the hardware before reporting ready to the updater.
    if(!prepareSpeech()){free(decoder);free(speech);return;}
    if(!initI2s())return;
    if(!codecEs8311Begin()){i2s_driver_uninstall(kI2sPort);return;}
    queue=xQueueCreate(8,sizeof(Alert));
    if(!queue){i2s_driver_uninstall(kI2sPort);return;}
    ready=xTaskCreatePinnedToCore(worker,"alerts",4096,nullptr,2,nullptr,1)==pdPASS;
}
bool audioQueueAlert(int type,int account) {
    if(!ready.load() || type<0||type>5||account<0||account>1)return false;
    if(!audible())return true;
    Alert a{type,account};return xQueueSend(queue,&a,0)==pdTRUE;
}
void audioObserveSignIn(int account,bool required,bool healthy) {
    signInState[account]=required?signInAlert::State::Required:
        healthy?signInAlert::State::Healthy:signInAlert::State::Unknown;
}
void audioToggleMute() {muted=!muted.load();if(muted)digitalWrite(kAmpEnable,HIGH);}
bool audioQueueBatteryWarning(bool critical,bool preview){
    if(!ready.load()||!audible())return false;
    Alert a(critical?7:6,-1,preview);return xQueueSend(queue,&a,0)==pdTRUE;
}
bool audioSetVolume(int percent) {
    volume=max(0,min(100,percent));
    Preferences p;
    return p.begin("oa-display",false)&&p.putUInt("volume",volume.load())==sizeof(uint32_t);
}
bool audioMuted(){return muted.load();}
bool audioReady(){return ready.load();}
int audioVolume(){return volume.load();}
uint32_t audioPlayed(){return played.load();}
uint32_t audioFailed(){return failed.load();}
