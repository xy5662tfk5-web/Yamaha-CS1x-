#include "cs1x/sysex.hpp"
#include <algorithm>
#include <array>
#include <cassert>
#include <cstdint>
#include <iostream>
#include <vector>

namespace {
std::vector<std::uint8_t> packet(std::uint8_t cmd,std::uint8_t addr,std::uint8_t idx,
                                 std::size_t len,const std::array<std::uint8_t,8>* name=nullptr) {
    std::vector<std::uint8_t> p(len,0x40);
    p[0]=0xF0;p[1]=0x43;p[2]=0;p[3]=0x4B;p[4]=0;p[5]=cmd;p[6]=addr;p[7]=idx;
    if(name) std::copy(name->begin(),name->end(),p.begin()+9);
    p[len-1]=0xF7;p[len-2]=0;
    std::uint32_t sum=0;for(std::size_t i=5;i+1<p.size()-1;++i)sum+=p[i];
    p[len-2]=static_cast<std::uint8_t>((0x80u-(sum&0x7Fu))&0x7Fu);return p;
}
std::vector<std::uint8_t> record(std::uint8_t slot) {
    std::array<std::uint8_t,8> n={'B','A','N','K','0','0','0','0'};
    n[4]='0'+(slot/100)%10;n[5]='0'+(slot/10)%10;n[6]='0'+slot%10;
    std::vector<std::uint8_t> out;
    auto add=[&](std::vector<std::uint8_t> p){out.insert(out.end(),p.begin(),p.end());};
    add(packet(0x2E,0x70,slot,57,&n));add(packet(0x15,0x70,slot,32));
    add(packet(0x09,0x70,slot,20));
    for(std::uint8_t i=0;i<4;++i)add(packet(0x29,0x71+i,slot,52));
    return out;
}
std::vector<std::uint8_t> editBuffer() {
    const std::array<std::uint8_t,8> n={'A','P','-','D','E','M','O','1'};
    std::vector<std::uint8_t> out;auto add=[&](std::vector<std::uint8_t> p){out.insert(out.end(),p.begin(),p.end());};
    add(packet(0x29,0x60,1,52));add(packet(0x17,0x60,0,34));add(packet(0x2E,0x60,0,57,&n));
    add(packet(0x29,0x60,2,52));add(packet(0x09,0x60,0,20));
    add(packet(0x29,0x60,3,52));add(packet(0x29,0x60,4,52));return out;
}
}
int main(){
    const std::vector<std::uint8_t> digits={'1','2','3','4','5','6','7','8','9'};
    std::uint32_t crc=0xFFFFFFFFu;for(auto b:digits){crc^=b;for(int i=0;i<8;++i){auto m=0u-(crc&1u);crc=(crc>>1u)^(0xEDB88320u&m);}}
    assert((~crc)==0xCBF43926u);
    auto edit=editBuffer();auto em=cs1x::splitSysEx(edit);cs1x::Performance ep;
    assert(em.size()==7 && cs1x::parsePerformance(em,ep));
    assert(ep.displayName=="AP-DEMO1" && ep.byteSize==319 && ep.checksumValid && ep.toBytes()==edit);
    const std::array<std::uint8_t,8> n={'B','a','n','g','i','n','2',' '};
    std::vector<std::uint8_t> single;
    auto add=[&](std::vector<std::uint8_t> p){single.insert(single.end(),p.begin(),p.end());};
    add(packet(0x2E,0x70,0,57,&n));add(packet(0x17,0x70,0,34));add(packet(0x09,0x70,0,20));
    for(std::uint8_t i=0;i<4;++i)add(packet(0x29,0x71+i,0,52));
    auto sm=cs1x::splitSysEx(single);cs1x::Performance sp;
    assert(cs1x::parsePerformance(sm,sp) && sp.displayName=="Bangin2" && sp.toBytes()==single);
    std::vector<std::uint8_t> bankBytes;
    auto badd=[&](std::vector<std::uint8_t> p){bankBytes.insert(bankBytes.end(),p.begin(),p.end());};
    badd({0xF0,0x43,0x10,0x4C,0x08,0x04,0x04,0x04,0xF7});
    for(std::uint16_t i=0;i<128;++i)badd(record(static_cast<std::uint8_t>(i)));
    badd({0xF0,0x43,0,0x4B,0,0x18,0x50,0,0xF7});
    auto bm=cs1x::splitSysEx(bankBytes);auto bank=cs1x::parsePerformanceBank(bm);
    assert(bank.complete && bank.performances.size()==128 && bank.prefixMessages.size()==1 &&
           bank.trailingMessages.size()==1 && bank.toBytes()==bankBytes);
    auto broken=em;broken[0].bytes[12]^=1;cs1x::Performance bad;
    assert(!cs1x::parsePerformance(broken,bad));
    std::cout<<"CS1x SysEx parser tests passed.\n";return 0;
}
