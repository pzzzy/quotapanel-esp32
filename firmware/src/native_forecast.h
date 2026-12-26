#pragma once
#include <vector>
#include <stdint.h>
namespace nativeforecast {
struct Sample { double at,used; };
struct Estimate {
    const char* state="learning";const char* confidence="LOW";
    double seconds=-1,lowSeconds=-1,highSeconds=-1,rate=-1,pointsConsumed=0;
    bool historical=false;int historyAgeSeconds=0;
    int64_t asOf=0;int coverageSeconds=0;bool resetFirst=false,resetPossible=false;
};
Estimate estimate(std::vector<Sample> samples,double remaining,int64_t reset,int64_t now);

// Pick the first quota likely to run out. A shorter ETA after a reset is
// less relevant than a longer ETA before one. Keep input order for ties.
struct WindowChoice {
    int index=-1;
    bool partial=false;
    void consider(int i,bool exhausted,double seconds,bool resetPossible,bool resetFirst){
        partial|=seconds<0;
        int rank=exhausted?0:seconds<0?4:resetFirst?3:resetPossible?2:1;
        if(rank<bestRank||(rank==bestRank&&seconds<bestSeconds)){
            index=i;bestRank=rank;bestSeconds=seconds;
        }
    }
private:
    int bestRank=5;
    double bestSeconds=0;
};
}
