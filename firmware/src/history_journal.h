// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <cstring>
#include <cmath>

namespace historyjournal {
// Keep the alpha.1/alpha.2 layout: upgrades retain existing history.
struct Record {uint32_t magic,sequence,identity,window,reset,at;float used;uint32_t crc;};
static_assert(sizeof(Record)==32,"Journal record layout");
constexpr uint32_t MAGIC=0x3148414f,SECTOR=4096;
inline uint32_t hashBytes(const void* bytes,size_t size){
    uint32_t h=2166136261u;auto p=(const uint8_t*)bytes;
    for(size_t i=0;i<size;i++)h=(h^p[i])*16777619u;
    return h;
}
inline bool valid(const Record& r){
    return r.magic==MAGIC && r.sequence && r.at &&
        r.crc==hashBytes(&r,sizeof(r)-4) && std::isfinite(r.used) && r.used>=0 && r.used<=100;
}
inline bool newer(uint32_t a,uint32_t b){return (int32_t)(a-b)>0;}
inline bool checkpoint(const Record& r,const Record* latest,const Record* saved){
    if(!latest||!saved)return true;
    if(r.reset!=latest->reset||r.used<latest->used)return true;
    if(r.reset!=saved->reset||r.used<saved->used)return true;
    // Five-minute heartbeat; save changes of >=1 point within one minute.
    return r.at>=saved->at && (r.at-saved->at>=300 ||
        (r.at-saved->at>=60 && r.used-saved->used>=1));
}
// Storage supplies size(), read(), write(), erase(). Tests use NOR semantics.
template<class Storage> class Journal {
    Storage& storage;
    uint32_t sequence=0,index=0;
    bool found=false;
public:
    explicit Journal(Storage& s):storage(s){}
    template<class Visitor> bool restore(Visitor visit){
        sequence=0;index=0;found=false;
        if(!storage.size()||storage.size()%SECTOR)return false;
        for(uint32_t i=0;i<storage.size()/sizeof(Record);i++){
            Record r;if(!storage.read(i*sizeof(r),&r,sizeof(r)))return false;
            if(!valid(r))continue;
            visit(r);
            if(!found||newer(r.sequence,sequence)){sequence=r.sequence;index=i+1;found=true;}
        }
        return true;
    }
    bool append(Record& r){
        if(!storage.size()||storage.size()%SECTOR)return false;
        const uint32_t slots=storage.size()/sizeof(Record),perSector=SECTOR/sizeof(Record);
        index%=slots;Record existing;
        if(!storage.read(index*sizeof(Record),&existing,sizeof(existing)))return false;
        bool erased=true;
        for(size_t i=0;i<sizeof(existing);i++)if(((uint8_t*)&existing)[i]!=0xff)erased=false;
        // A torn record cannot be overwritten on NOR; skip to the next sector.
        if(index%perSector && !erased)index=((index/perSector+1)*perSector)%slots;
        if(index%perSector==0&&!storage.erase(index*sizeof(Record),SECTOR))return false;
        Record next=r;next.magic=MAGIC;next.sequence=sequence+1;
        if(!next.sequence)next.sequence=1; // zero marks a RAM-only sample
        next.crc=hashBytes(&next,sizeof(next)-4);
        // A write may reach flash even if its acknowledgement or readback
        // fails. Never reuse its sequence or erase it on a readback retry.
        sequence=next.sequence;
        const uint32_t offset=index*sizeof(Record);
        if(!storage.write(offset,&next,sizeof(next)))return false;
        index=(index+1)%slots;
        Record verify;
        if(!storage.read(offset,&verify,sizeof(verify))||memcmp(&next,&verify,sizeof(next)))return false;
        found=true;r=next;return true;
    }
};

// The live ring also works without a writable journal. A partial restore
// cannot establish the newest sequence or where it is safe to erase.
template<class Storage> class History {
    Journal<Storage> journal;
    Record* records=nullptr;
    uint32_t capacity=0,count=0,cursor=0,unsaved=0;
    bool ready=false;

    // Sequence zero records only exist in RAM, so their unused checksum can
    // flag a failed checkpoint without growing the ring or changing flash.
    static bool retry(const Record& r){return !r.sequence&&r.crc!=0;}
    void remember(const Record& r){
        if(count==capacity&&retry(records[cursor]))unsaved--;
        records[cursor]=r;
        if(retry(r))unsaved++;
        cursor=(cursor+1)%capacity;
        if(count<capacity)count++;
    }
public:
    explicit History(Storage& storage):journal(storage){}
    void begin(Record* buffer,uint32_t slots){
        records=buffer;capacity=buffer?slots:0;
        count=cursor=unsaved=0;
        ready=capacity&&journal.restore([this](const Record& r){remember(r);});
        if(!ready)count=cursor=0; // Ignore incomplete history until a clean boot.
    }
    uint32_t size()const{return count;}
    const Record& operator[](uint32_t i)const{return records[i];}
    bool persistent()const{return ready&&!unsaved;}
    bool add(uint32_t identity,uint32_t window,uint32_t reset,uint32_t at,float used,bool force=false){
        if(!capacity||!at||!std::isfinite(used)||used<0||used>100)return false;
        const Record *latest=nullptr,*saved=nullptr;
        Record *pending=nullptr,*duplicate=nullptr;
        for(uint32_t i=0;i<count;i++){
            auto& r=records[i];
            if(r.identity!=identity||r.window!=window)continue;
            if(r.reset==reset&&r.at==at&&r.used==used)duplicate=&r;
            if(!latest||r.at>latest->at)latest=&r;
            if(r.sequence&&(!saved||r.at>saved->at))saved=&r;
            if(retry(r))pending=&r;
        }
        if(duplicate&&(!force||duplicate->sequence))return ready&&!pending;
        Record r{MAGIC,0,identity,window,reset,at,used,0};
        if(ready&&(force||pending||checkpoint(r,latest,saved))){
            if(!journal.append(r))r.crc=1;
            if(pending){pending->crc=0;unsaved--;}
        }
        if(duplicate){
            *duplicate=r;
            if(retry(r))unsaved++;
        }else remember(r);
        return ready&&!retry(r);
    }
};
}
