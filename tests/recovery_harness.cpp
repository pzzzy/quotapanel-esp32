#include "../firmware/src/recovery_policy.h"
#include <cassert>
#include <cstring>
#include <climits>
int main(){
    using namespace recovery;
    Calendar first{2026,10,27,8,0,0},last{2027,1,25,8,0,0};
    assert(certificateTime(first,last,first)==0);assert(certificateTime(first,last,last)==0);
    assert(certificateTime(first,last,{2026,10,27,7,59,59})==-1);
    assert(certificateTime(first,last,{2027,1,25,8,0,1})==1);
    assert(certificateTime(first,last,{2026,12,31,23,59,59})==0);
    assert(compare({2024,2,29,0,0,0},{2024,3,1,0,0,0})<0);
    assert(compare({2027,1,1,0,0,0},{2026,12,31,23,59,59})>0);
    for(int code=-20;code<=599;code++)assert(refreshDefinitelyUnsent(code)==(code==-1));
    for(int code=-20;code<=599;code++)assert(retryQuotaRead(code,0)==(code==-1||code==-5||code==-11));
    assert(!retryQuotaRead(-1,-0x2700));
    assert(!retryQuotaRead(-1,-0x3000));
    assert(!refreshDue(1000,1301,0));
    assert(refreshDue(1000,1300,0));
    assert(!refreshDue(1000,999,1001));
    assert(!retryUnauthorized(1000,701,0));
    assert(!retryUnauthorized(1000,700,1001));
    assert(retryUnauthorized(1000,700,1000));
    assert(!strcmp(refreshFailure(401,"refresh_token_expired"),"refresh_token_expired"));
    assert(!strcmp(refreshFailure(400,"refresh_token_invalidated"),"refresh_token_revoked"));
    assert(!strcmp(refreshFailure(400,"refresh_token_reused"),"refresh_token_reused"));
    assert(!strcmp(refreshFailure(400,"invalid_grant"),"refresh_grant_rejected"));
    assert(!strcmp(refreshFailure(503,"invalid_grant"),"refresh_outcome_unknown"));
    assert(!strcmp(refreshFailure(-11,""),"refresh_outcome_unknown"));
    assert(!strcmp(refreshFailure(200,""),"refresh_response_invalid"));
    assert(retryMs(1,0)==5000);assert(retryMs(2,0)==15000);
    assert(retryMs(3,0)==30000);assert(retryMs(4,0)==60000);
    assert(retryMs(5,0)==120000);assert(retryMs(6,0)==300000);
    assert(retryMs(UINT_MAX,0)==300000);assert(retryMs(1,120)==120000);
    assert(retryMs(1,UINT_MAX)==3600000);
    Cooldown slots[2];
    slots[0].start(UINT32_MAX-999,120);
    assert(slots[0].remaining(0)==119000);
    assert(slots[1].remaining(0)==0);
    assert(nextDelay(true,17500,1,119000,0)==12500);
    assert(nextDelay(true,31000,1,0,0)==1000);
    assert(nextDelay(false,17500,2,50000,0)==15000);
    slots[1].start(0,UINT_MAX);
    assert(slots[1].remaining(0)==3600000);
    assert(nextDelay(false,17000,2,slots[0].remaining(10000),slots[1].remaining(10000))==109000);
    assert(slots[0].remaining(119000)==0);
    assert(slots[0].remaining(UINT32_MAX)==0);
    assert(!strcmp(requestError(-1,-0x2700),"TLS CERTIFICATE ERROR"));
    assert(!strcmp(requestError(-1,-0x3000),"TLS CERTIFICATE ERROR"));
    assert(!strcmp(requestError(-1,0),"CONNECTION FAILED"));
    assert(!strcmp(requestError(401,0),"SIGN IN AGAIN"));
    assert(!strcmp(requestError(429,0),"SERVER RATE LIMIT"));
    assert(!strcmp(requestError(503,0),"SERVER UNAVAILABLE"));
}
