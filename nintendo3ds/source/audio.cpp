#include "audio.h"
#include "sound_ids.h"
#include <3ds.h>
#include <array>
#include <atomic>
#include <vector>
#include <memory>
#include <exception>
#include <cstdio>
#include <cstring>
#include <algorithm>
namespace port3ds {
namespace {
constexpr unsigned voice_count=8, voice_bytes=128*1024, chunk_bytes=32768, bank_chunk_bytes=16384, cache_bytes=4*1024*1024;
unsigned read32(FILE* f) { unsigned char b[4]; if(std::fread(b,1,4,f)!=4) return ~0u; return b[0]|b[1]<<8|b[2]<<16|unsigned(b[3])<<24; }
}
struct Audio::Impl {
    struct Effect { unsigned id,offset,samples,priority,flags; unsigned cached=~0u,bank=0; int extra_index=-1; };
    struct Voice {
        ndspWaveBuf wave{},tail{};unsigned segment=0,sent=0;bool segmented=false; unsigned id=~0u,priority=0,capacity=0;
        char* data=nullptr;unsigned offset=0,bytes=0,filled=0,bank=0;
        uint32_t generation=0;
        std::atomic<unsigned> audible_sample{~0u};mutable std::atomic<u64> audible_clock{0};
        std::atomic<unsigned> pending{0};std::atomic<bool> cancelled{false};
    };
    std::vector<Effect> effects;std::array<short,audio_sound_limit> effect_index;
    // Small allocations tolerate fragmentation after native scenario reloads.
    std::array<std::unique_ptr<char[]>,cache_bytes/bank_chunk_bytes> pcm;
    std::array<char,bank_chunk_bytes> stream_scratch{};
    unsigned resident=0,stream_slot=0;
    std::vector<std::vector<char>> extra_pcm;
    struct Bank {FILE* file=nullptr;long base=0;unsigned size=0;};
    std::array<Bank,2> banks{};
    std::atomic<unsigned> streamed{0};
#ifdef __3DS__
    mutable LightLock voice_lock{};
    Impl() { LightLock_Init(&voice_lock); }
    void lock() const { LightLock_Lock(&voice_lock); }
    void unlock() const { LightLock_Unlock(&voice_lock); }
#else
    mutable std::atomic_flag voice_lock=ATOMIC_FLAG_INIT;
    void lock() const {while(voice_lock.test_and_set(std::memory_order_acquire))svcSleepThread(1000);}
    void unlock() const {voice_lock.clear(std::memory_order_release);}
#endif
    std::array<Voice,voice_count> voices{};
    ndspWaveBuf music[3]{};
    char* linear=nullptr;
    char track_paths[3][256]{};
    FILE* file=nullptr;
    Thread thread=nullptr;
    std::atomic<bool> running{false}, paused{false};
    std::atomic<unsigned> underruns{0}, io_errors{0}, buffers{0}, track{0};
    AudioStats counters;
    float music_gain=1,effects_gain=1;
    std::array<std::array<float,2>,voice_count> voice_mix{};
    char message[100]="Audio not loaded";
    u64 last_played[audio_sound_limit]{};
    unsigned next_track=1,sample_bytes=2;bool long_voice=false;
    bool open_track() {
        if(file) std::fclose(file);
        file=std::fopen(track_paths[next_track-1],"rb");
        track=next_track; next_track=next_track%3+1;
        if(!file) {++io_errors;return false;} return true;
    }
    bool fill(ndspWaveBuf& b) {
        auto* dst=(char*)b.data_vaddr;
        unsigned filled=0;
        while(filled<chunk_bytes) {
            if(!file && !open_track()) return false;
            const auto n=std::fread(dst+filled,1,chunk_bytes-filled,file);
            filled+=n;
            if(filled==chunk_bytes) break;
            if(std::ferror(file)) {++io_errors;return false;}
            if(!n && std::ftell(file)==0) {++io_errors;return false;}
            if(!open_track()) return false;
        }
        b.nsamples=chunk_bytes/4;b.status=NDSP_WBUF_FREE;
        lock();
        DSP_FlushDataCache(dst,chunk_bytes);ndspChnWaveBufAdd(0,&b);++buffers;
        unlock();
        return true;
    }
    unsigned find_speech_onset(const char* pcm_data,unsigned bytes,unsigned offset) const {
        for(unsigned at=0;at+256*sample_bytes<=bytes;at+=256*sample_bytes){unsigned energy=0;
            for(unsigned i=0;i<256;++i){int value=sample_bytes==1?int(static_cast<signed char>(pcm_data[at+i])):int(static_cast<int16_t>(uint16_t(static_cast<unsigned char>(pcm_data[at+i*2]))|uint16_t(static_cast<unsigned char>(pcm_data[at+i*2+1]))<<8))/256;energy+=unsigned(std::abs(value));}
            if(energy>=256*3)return (offset+at)/sample_bytes+256;
        }
        return ~0u;
    }
    void detect_speech(Voice& v,const char* pcm_data,unsigned bytes,unsigned offset) const {
        if(v.audible_sample.load(std::memory_order_relaxed)!=~0u)return;
        const unsigned onset=find_speech_onset(pcm_data,bytes,offset);
        if(onset!=~0u)v.audible_sample.store(onset,std::memory_order_release);
    }
    // At most one 16 KiB effect read per pass; refill music before SFX work.
    // All SD effect IO is on this thread. Main-thread short effects use RAM.
    void stream_effect() {
        for(unsigned n=0;n<voice_count;++n){
            const unsigned slot_idx=stream_slot++%voice_count;
            auto& v=voices[slot_idx];
            lock();
            if(!v.pending.load(std::memory_order_relaxed)){unlock();continue;}
            if(v.cancelled.load(std::memory_order_relaxed)){v.pending.store(0,std::memory_order_release);unlock();continue;}
            const uint32_t gen=v.generation;
            const unsigned bank_idx=v.bank;
            const bool segmented=v.segmented;
            unsigned sent=0,filled=v.filled,segment=0,total_bytes=v.bytes,target=v.bytes,to_read=0,file_offset=0;
            if(segmented){
                auto& wave=v.segment%2?v.tail:v.wave;
                if(wave.status==NDSP_WBUF_QUEUED || wave.status==NDSP_WBUF_PLAYING){unlock();continue;}
                sent=v.sent;
                segment=v.segment;
                target=std::min(voice_bytes,total_bytes-sent);
                to_read=std::min(bank_chunk_bytes,target-filled);
                file_offset=v.offset+sent+filled;
            } else {
                to_read=std::min(bank_chunk_bytes,total_bytes-filled);
                file_offset=v.offset+filled;
            }
            const bool need_onset=v.audible_sample.load(std::memory_order_relaxed)==~0u;
            unlock();

            const auto& bank=banks[bank_idx];
            const bool ok=std::fseek(bank.file,bank.base+long(file_offset),SEEK_SET)==0 &&
                          std::fread(stream_scratch.data(),1,to_read,bank.file)==to_read;
            const unsigned onset=(ok && need_onset)?find_speech_onset(stream_scratch.data(),to_read,sent+filled):~0u;

            lock();
            if(v.generation!=gen || v.cancelled.load(std::memory_order_relaxed) || !v.pending.load(std::memory_order_relaxed)){
                unlock();
                return;
            }
            if(!ok){
                ++io_errors;
                v.pending.store(0,std::memory_order_release);
                unlock();
                return;
            }
            if(need_onset && onset!=~0u && v.audible_sample.load(std::memory_order_relaxed)==~0u)
                v.audible_sample.store(onset,std::memory_order_release);
            if(segmented){
                char* dst=v.data+(segment%2)*voice_bytes;
                std::memcpy(dst+filled,stream_scratch.data(),to_read);
                v.filled=filled+to_read;
                if(v.filled==target){
                    DSP_FlushDataCache(dst,target);
                    auto& wave=segment%2?v.tail:v.wave;
                    wave={};wave.data_vaddr=dst;wave.nsamples=target/sample_bytes;
                    ndspChnWaveBufAdd(slot_idx+1,&wave);
                    if(!sent)++streamed;
                    v.sent=sent+target;v.filled=0;v.segment=segment+1;
                    if(v.sent==total_bytes)v.pending.store(0,std::memory_order_release);
                }
            } else {
                std::memcpy(v.data+filled,stream_scratch.data(),to_read);
                v.filled=filled+to_read;
                if(v.filled==total_bytes){
                    DSP_FlushDataCache(v.data,total_bytes);
                    ndspChnWaveBufAdd(slot_idx+1,&v.wave);
                    ++streamed;
                    v.pending.store(0,std::memory_order_release);
                }
            }
            unlock();
            return;
        }
    }
    static void stream(void* arg) {
        auto& s=*(Impl*)arg;
        bool starved=false;
        while(s.running.load()) {
            if(!s.paused.load()) {
                unsigned done=0;for(auto& b:s.music) if(b.status==NDSP_WBUF_DONE) ++done;
                if(done==3 && !starved) {++s.underruns;starved=true;}
                for(auto& b:s.music) if(b.status==NDSP_WBUF_DONE) {
                    if(!s.fill(b)) {s.running=false;break;}
                    starved=false;
                }
            }
            if(!s.paused.load())s.stream_effect();
            svcSleepThread(5000000);
        }
    }
    void close() {
        running=false;
        if(thread) {threadJoin(thread,U64_MAX);threadFree(thread);thread=nullptr;}
        if(linear) {
            for(unsigned i=0;i<=voice_count;++i) ndspChnWaveBufClear(i);
            linearFree(linear);linear=nullptr;
        }
        if(file) {std::fclose(file);file=nullptr;}
        for(auto& bank:banks)if(bank.file){std::fclose(bank.file);bank={};}
        for(auto& block:pcm)block.reset();
        std::vector<Effect>().swap(effects);std::vector<std::vector<char>>().swap(extra_pcm);resident=0;counters.ready=false;
    }
    ~Impl() {close();}
};
Audio::Audio():impl_(new Impl) {}
Audio::~Audio()=default;
bool Audio::load(const char* root,bool dsp_ready,const char* music_prefix,const char* effects_path,unsigned cache_limit,bool music_only,bool single_track,const char* fallback_effects_path) {
    auto& s=*impl_;s.close();s.counters={};s.underruns=0;s.io_errors=0;s.buffers=0;s.track=0;s.next_track=1;s.streamed=0;s.stream_slot=0;s.effect_index.fill(-1);s.long_voice=false;
    std::fill(std::begin(s.last_played),std::end(s.last_played),0);
    auto fail=[&](const char* m) {s.close();std::snprintf(s.message,sizeof s.message,"%s",m);return false;};
    if(!dsp_ready) return fail("DSP unavailable: check /3ds/dspfirm.cdc");
    try {
        char path[256];
        const int length=effects_path?std::snprintf(path,sizeof path,"%s",effects_path):std::snprintf(path,sizeof path,"%s/effects.bin",root);
        if(length<0 || unsigned(length)>=sizeof path)return fail("Audio path too long");
        for(unsigned i=0;i<3;++i) {
            const int n=std::snprintf(s.track_paths[i],sizeof s.track_paths[i],"%s/%s%u.pcm",root,music_prefix,single_track?1:i+1);
            if(n<0 || unsigned(n)>=sizeof s.track_paths[i])return fail("Music path too long");
        }
        if(!music_only){
        auto open_bank=[&](const char* name,unsigned bank)->const char*{
            std::unique_ptr<FILE,decltype(&std::fclose)> input(std::fopen(name,"rb"),&std::fclose);
            FILE* f=input.get();
            if(!f)return "Missing audio/effects.bin";
            char magic[8];
            if(std::fread(magic,1,8,f)!=8)return "Invalid audio header";
            const bool v2=!std::memcmp(magic,"OBWAUD2\0",8);
            const auto count=read32(f),size=read32(f),width=v2?read32(f):2;
            if((!v2 && std::memcmp(magic,"OBWAUD1\0",8)) || !count || count>1200 ||
               !size || size>64*1024*1024 || (width!=1 && width!=2) || (bank && width!=s.sample_bytes))
                return "Invalid or incompatible audio header";
            std::array<bool,audio_sound_limit> seen{};
            const auto start=s.effects.size();
            for(unsigned n=0;n<count;++n){
                Impl::Effect e{read32(f),read32(f),read32(f),read32(f),read32(f)};
                if(e.id>=audio_sound_limit || seen[e.id] || e.offset>size || !e.samples ||
                   e.samples>(size-e.offset)/width || e.samples>(e.id>=campaign_sound_base?2*1024*1024:voice_bytes*2)/width){
                    s.effects.resize(start);
                    return "Invalid audio effect bounds";
                }
                seen[e.id]=true;
                // Mission speech and any mission-specific responses win.
                if(bank && (e.id>=campaign_sound_base || s.effect_index[e.id]>=0))continue;
                e.bank=bank;
                s.effects.push_back(e);
            }
            const auto base=std::ftell(f);
            if(base<0 || std::fseek(f,0,SEEK_END) || std::ftell(f)!=base+long(size)){
                s.effects.resize(start);
                return "Invalid audio effect bounds";
            }
            s.sample_bytes=width;
            s.banks[bank]={input.release(),base,size};
            for(unsigned i=start;i<s.effects.size();++i){
                const auto& e=s.effects[i];
                s.effect_index[e.id]=short(i);
                s.long_voice|=e.samples*width>voice_bytes;
            }
            return nullptr;
        };
        if(const auto* error=open_bank(path,0))return fail(error);
        if(fallback_effects_path)open_bank(fallback_effects_path,1);
        const auto count=s.effects.size();
        // Cache the shortest effects first, so combat sounds remain immediate.
        // A fragmented heap may yield a smaller cache; uncached audio still
        // plays through the bounded background reader without dropping music.
        cache_limit=std::min(cache_bytes,cache_limit)/bank_chunk_bytes*bank_chunk_bytes;
        unsigned bytes_to_cache=s.banks[0].size;
        for(const auto& e:s.effects)if(e.bank && e.samples*s.sample_bytes<=voice_bytes*2)bytes_to_cache+=e.samples*s.sample_bytes;
        for(auto& block:s.pcm){if(s.resident>=bytes_to_cache || s.resident>=cache_limit)break;try{block.reset(new char[bank_chunk_bytes]);s.resident+=bank_chunk_bytes;}catch(const std::bad_alloc&){break;}}
        std::vector<unsigned> order(count);for(unsigned i=0;i<count;++i)order[i]=i;
        std::stable_sort(order.begin(),order.end(),[&](unsigned a,unsigned b){return s.effects[a].samples<s.effects[b].samples;});
        unsigned used=0;
        for(unsigned index:order){auto& effect=s.effects[index];const unsigned bytes=effect.samples*s.sample_bytes;
            if(bytes>voice_bytes*2 || bytes>s.resident-used)continue;
            const auto& bank=s.banks[effect.bank];FILE* f=bank.file;
            if(std::fseek(f,bank.base+long(effect.offset),SEEK_SET))return fail("Cannot seek audio effect");
            effect.cached=used;unsigned remaining=bytes;
            while(remaining){const unsigned pos=used%bank_chunk_bytes,n=std::min(remaining,bank_chunk_bytes-pos);
                if(std::fread(s.pcm[used/bank_chunk_bytes].get()+pos,1,n,f)!=n)return fail("Cannot read audio effect");
                used+=n;remaining-=n;
            }
        }
        }
        const unsigned voice_storage=music_only?0:(voice_count+(s.long_voice?1:0))*voice_bytes;
        s.linear=(char*)linearAlloc(voice_storage+3*chunk_bytes);
        if(!s.linear) return fail("Not enough linear memory for audio");
        for(unsigned i=0;i<=voice_count;++i) {
            ndspChnReset(i);ndspChnSetRate(i,22050);ndspChnSetInterp(i,NDSP_INTERP_LINEAR);
            ndspChnSetFormat(i,i?(s.sample_bytes==1?NDSP_FORMAT_MONO_PCM8:NDSP_FORMAT_MONO_PCM16):NDSP_FORMAT_STEREO_PCM16);
            float mix[12]={};mix[0]=mix[1]=i?0.5f*s.effects_gain:0.25f*s.music_gain;ndspChnSetMix(i,mix);
        }
        for(unsigned i=0;i<voice_count;++i) {s.voices[i].wave={};s.voices[i].tail={};s.voices[i].generation=0;s.voices[i].pending=0;s.voices[i].cancelled=false;s.voices[i].id=~0u;s.voices[i].audible_sample=~0u;s.voices[i].audible_clock=0;s.voices[i].data=music_only?nullptr:s.linear+(i?i+(s.long_voice?1:0):0)*voice_bytes;s.voices[i].capacity=(music_only?0:voice_bytes)*((!i && s.long_voice)?2:1);}
        for(unsigned i=0;i<3;++i) {
            s.music[i]={};s.music[i].data_vaddr=s.linear+voice_storage+i*chunk_bytes;
            if(!s.fill(s.music[i])) return fail("Cannot stream music");
        }
        s.paused=false;s.running=true;
        // Keep the streaming thread on Core 0 so Core 0 and Core 1 never race on
        // libctru's unsynchronized dsp::DSP / fs:USER IPC handles.
#ifdef __3DS__
        s32 main_prio=0x30;
        svcGetThreadPriority(&main_prio,CUR_THREAD_HANDLE);
        const int preferred_prio=std::max(0x18,int(main_prio)-2);
        s.thread=threadCreate(Impl::stream,&s,16*1024,preferred_prio,0,false);
        if(!s.thread) s.thread=threadCreate(Impl::stream,&s,16*1024,main_prio,0,false);
        if(!s.thread) s.thread=threadCreate(Impl::stream,&s,16*1024,0x31,0,false);
#else
        s.thread=threadCreate(Impl::stream,&s,16*1024,0x2e,0,false);
#endif
        if(!s.thread) return fail("Cannot create music streaming thread");
        s.counters.ready=true;std::snprintf(s.message,sizeof s.message,music_only?"Music-only streaming / %u KiB SFX cache":"Music + 8 voices / %u KiB SFX cache",s.resident/1024);return true;
    } catch(const std::bad_alloc&) {return fail("Not enough heap memory for audio");}
      catch(const std::exception&) {return fail("Cannot load audio");}
}
void Audio::unload(){impl_->close();}
bool Audio::register_pcm(unsigned id,const char* pcm8,unsigned samples,unsigned priority,unsigned flags){
    auto& s=*impl_;
    if(!s.counters.ready || id>=audio_sound_limit || !pcm8 || !samples || !s.voices[1].capacity)return false;
    const unsigned bytes=samples*s.sample_bytes;
    if(bytes>voice_bytes)return false;
    std::vector<char> converted(bytes);
    if(s.sample_bytes==1)std::memcpy(converted.data(),pcm8,samples);
    else for(unsigned i=0;i<samples;++i){
        const int16_t v=int16_t(static_cast<signed char>(pcm8[i])<<8);
        converted[i*2]=char(uint16_t(v)&255);
        converted[i*2+1]=char(uint16_t(v)>>8);
    }
    s.lock();
    if(s.effect_index[id]>=0){s.unlock();return false;}
    s.extra_pcm.push_back(std::move(converted));
    const int extra_idx=int(s.extra_pcm.size()-1);
    s.effects.push_back(Impl::Effect{id,0,samples,priority,flags,~0u,0,extra_idx});
    s.effect_index[id]=short(s.effects.size()-1);
    s.unlock();
    return true;
}
void Audio::reset() {
    auto& s=*impl_;if(!s.counters.ready) return;
    s.lock();
    for(unsigned i=0;i<voice_count;++i) {
        auto& v=s.voices[i];
        ++v.generation;
        v.cancelled.store(true,std::memory_order_relaxed);
        v.pending.store(0,std::memory_order_release);
        ndspChnWaveBufClear(i+1);
        v.wave={};v.tail={};v.id=~0u;
    }
    s.unlock();
    std::fill(std::begin(s.last_played),std::end(s.last_played),0);
}
void Audio::set_volume(unsigned music,unsigned effects){
    auto& s=*impl_;
    s.music_gain=std::min(100u,music)/100.f;
    s.effects_gain=std::min(100u,effects)/100.f;
    if(!s.counters.ready)return;
    s.lock();
    float mix[12]={};mix[0]=mix[1]=.25f*s.music_gain;ndspChnSetMix(0,mix);
    for(unsigned i=0;i<voice_count;++i){
        mix[0]=s.voice_mix[i][0]*s.effects_gain;
        mix[1]=s.voice_mix[i][1]*s.effects_gain;
        ndspChnSetMix(i+1,mix);
    }
    s.unlock();
}
void Audio::update(const SoundEvent* events,unsigned count,int cx,int cy,bool paused) {
    auto& s=*impl_;if(!s.counters.ready) return;
    const bool was=s.paused.exchange(paused);
    if(was!=paused){s.lock();for(unsigned i=0;i<=voice_count;++i) ndspChnSetPaused(i,paused);s.unlock();}
    if(paused) return;
    const auto now=osGetTime();
    for(unsigned n=0;n<count;++n) {
        const auto& e=events[n];
        const int distance=e.x||e.y?std::max(0,std::max(cx-e.x,e.x-cx-400))+std::max(0,std::max(cy-e.y,e.y-cy-240)):0;
        if(distance>=512) {++s.counters.culled;continue;}
        const int index=e.id<audio_sound_limit?s.effect_index[e.id]:-1;
        if(index<0) {++s.counters.missing;continue;}
        auto it=s.effects.begin()+index;
        if(now-s.last_played[e.id]<80) continue;
        unsigned slot=voice_count,priority=it->priority;bool duplicate=false;
        s.lock();
        for(unsigned i=0;i<voice_count;++i) {
            auto& v=s.voices[i];if(it->samples*s.sample_bytes>v.capacity && !(i==0 && s.long_voice && it->samples*s.sample_bytes>voice_bytes*2))continue;
            if(v.pending.load(std::memory_order_relaxed)){if(v.id==e.id && (it->flags&0x10))duplicate=true;continue;}const bool busy=v.wave.status==NDSP_WBUF_QUEUED || v.wave.status==NDSP_WBUF_PLAYING || v.tail.status==NDSP_WBUF_QUEUED || v.tail.status==NDSP_WBUF_PLAYING;
            if(busy && v.id==e.id && (it->flags&0x10)) duplicate=true;
            if(!busy) {slot=i;priority=0;}
            else if(v.priority<priority) {slot=i;priority=v.priority;}
        }
        if(duplicate) {s.unlock();continue;}
        if(slot==voice_count) {s.unlock();++s.counters.voice_drops;continue;}
        auto& v=s.voices[slot];++v.generation;v.pending.store(0,std::memory_order_relaxed);ndspChnWaveBufClear(slot+1);v.wave={};v.tail={};v.segmented=it->samples*s.sample_bytes>voice_bytes*2;v.segment=v.sent=0;v.audible_sample=~0u;v.audible_clock=0;
        const unsigned total_bytes=it->samples*s.sample_bytes;
        const bool in_ram=it->cached!=~0u || it->extra_index>=0;
        if(it->extra_index>=0){
            std::memcpy(v.data,s.extra_pcm[it->extra_index].data(),total_bytes);
        }else{
            unsigned offset=it->cached,remaining=total_bytes,copied=0;
            while(offset!=~0u && remaining) {
                const unsigned position=offset%bank_chunk_bytes,bytes=std::min(remaining,bank_chunk_bytes-position);
                std::memcpy(v.data+copied,s.pcm[offset/bank_chunk_bytes].get()+position,bytes);
                offset+=bytes;copied+=bytes;remaining-=bytes;
            }
        }
        if(in_ram) s.detect_speech(v,v.data,total_bytes,0);
        if(in_ram) DSP_FlushDataCache(v.data,total_bytes);
        v.wave.data_vaddr=v.data;v.wave.nsamples=it->samples;v.id=e.id;v.priority=it->priority;
        const float pan=e.x||e.y?std::max(-1.f,std::min(1.f,(e.x-cx-200)/400.f)):0;
        const float volume=0.6f*(512-distance)/512.f;
        s.voice_mix[slot]={{volume*(pan>0?1-pan:1),volume*(pan<0?1+pan:1)}};
        float mix[12]={};mix[0]=s.voice_mix[slot][0]*s.effects_gain;mix[1]=s.voice_mix[slot][1]*s.effects_gain;
        ndspChnSetMix(slot+1,mix);
        v.cancelled.store(false,std::memory_order_relaxed);
        if(in_ram){ndspChnWaveBufAdd(slot+1,&v.wave);++s.counters.played;}
        else {v.bank=it->bank;v.offset=it->offset;v.bytes=total_bytes;v.filled=0;v.pending.store(1,std::memory_order_release);}
        s.unlock();
        s.last_played[e.id]=now;
    }
}
AudioStats Audio::stats() const {
    const auto& s=*impl_;auto r=s.counters;r.music_underruns=s.underruns;r.io_errors=s.io_errors;
    const unsigned streamed=s.streamed.load();
    r.played+=streamed;r.streamed=streamed;r.cache_bytes=s.resident;
    r.music_buffers=s.buffers;r.music_track=s.track;
    if(r.ready) {
        r.dsp_drops=ndspGetDroppedFrames();
        s.lock();
        for(const auto& v:s.voices) if(v.wave.status==NDSP_WBUF_PLAYING || v.wave.status==NDSP_WBUF_QUEUED || v.tail.status==NDSP_WBUF_PLAYING || v.tail.status==NDSP_WBUF_QUEUED) ++r.voices;
        s.unlock();
    }
    return r;
}
bool Audio::playing(unsigned id) const {
 const auto& s=*impl_;if(!s.counters.ready)return false;
 s.lock();
 for(const auto& v:s.voices)if(v.id==id && !v.cancelled.load(std::memory_order_relaxed) && (v.wave.status==NDSP_WBUF_PLAYING || v.tail.status==NDSP_WBUF_PLAYING)){
  const auto now=osGetTime();
  if(!v.audible_clock.load())v.audible_clock=now;
  const auto onset=v.audible_sample.load(std::memory_order_acquire);
  const bool ok=onset!=~0u && now-v.audible_clock.load()>=u64(onset)*1000/22050;
  s.unlock();
  return ok;
 }
 s.unlock();
 return false;
}
bool Audio::active(unsigned id) const {
 const auto& s=*impl_;if(!s.counters.ready || !id)return false;
 auto busy=[](const ndspWaveBuf& wave){return wave.status==NDSP_WBUF_QUEUED || wave.status==NDSP_WBUF_PLAYING;};
 s.lock();
 for(const auto& v:s.voices)if(v.id==id && !v.cancelled.load(std::memory_order_relaxed) &&
     (v.pending.load(std::memory_order_relaxed) || busy(v.wave) || busy(v.tail))){s.unlock();return true;}
 s.unlock();
 return false;
}
bool Audio::contains(unsigned id)const{return id<audio_sound_limit && impl_->effect_index[id]>=0;}
const char* Audio::error() const {return impl_->message;}
}
