#include "../firmware/src/native_forecast.h"
#include <cassert>
#include <iostream>
#include <iomanip>

static void testWindowChoice(){
    nativeforecast::WindowChoice choice;
    assert(choice.index==-1);
    choice.consider(0,false,-1,false,false);
    choice.consider(1,false,-1,false,false);
    assert(choice.index==0&&choice.partial);
    choice.consider(2,false,100,true,true);
    assert(choice.index==2);
    choice.consider(3,false,200,true,false);
    assert(choice.index==3);
    choice.consider(4,false,400,false,false);
    choice.consider(5,false,300,false,false);
    choice.consider(6,false,300,false,false);
    choice.consider(7,false,10,true,true);
    assert(choice.index==5);
    choice.consider(8,false,0,false,false); // Estimate rounded to zero.
    choice.consider(9,true,0,false,false);
    assert(choice.index==9&&choice.partial);
}

int main(){testWindowChoice();long long now,reset;double remaining;int count;
 while(std::cin>>now>>reset>>remaining>>count){std::vector<nativeforecast::Sample>s;for(int i=0;i<count;i++){double t,u;std::cin>>t>>u;s.push_back({t,u});}auto r=nativeforecast::estimate(s,remaining,reset,now);
 std::cout<<std::setprecision(15)<<r.state<<' '<<r.confidence<<' '<<r.seconds<<' '<<r.lowSeconds<<' '<<r.highSeconds<<' '<<r.rate<<' '<<r.coverageSeconds<<' '<<r.resetFirst<<' '<<r.resetPossible<<' '<<r.historical<<' '<<r.historyAgeSeconds<<'\n';}}
