#include "cs1x/sysex.hpp"
#include <algorithm>
#include <utility>

namespace cs1x {
namespace {
bool packetIs(const SysExMessage& m, std::uint8_t cmd, std::uint8_t addr) noexcept {
    const auto& b=m.bytes;
    return b.size()>=9 && b.front()==0xF0 && b.back()==0xF7 && b[1]==0x43 &&
           b[3]==0x4B && b[5]==cmd && b[6]==addr;
}
std::string displayName(const std::array<std::uint8_t,8>& raw) {
    std::string s; s.reserve(8);
    for (auto c:raw) s.push_back(c>=0x20 && c<=0x7e ? static_cast<char>(c) : ' ');
    while (!s.empty() && s.back()==' ') s.pop_back();
    return s;
}
}
bool SysExMessage::isYamaha() const noexcept {
    return bytes.size()>=3 && bytes.front()==0xF0 && bytes[1]==0x43 && bytes.back()==0xF7;
}
bool SysExMessage::isCs1x() const noexcept { return isYamaha() && bytes.size()>=8 && bytes[3]==0x4B; }
bool SysExMessage::hasValidCs1xChecksum() const noexcept {
    if (!isCs1x() || bytes.size()<12) return false;
    std::uint32_t sum=0;
    for (std::size_t i=5;i+1<bytes.size();++i) sum+=bytes[i];
    return (sum&0x7F)==0;
}
std::uint8_t SysExMessage::command() const noexcept { return bytes.size()>5?bytes[5]:0; }
std::uint8_t SysExMessage::address() const noexcept { return bytes.size()>6?bytes[6]:0; }
std::uint8_t SysExMessage::index() const noexcept { return bytes.size()>7?bytes[7]:0; }

std::vector<std::uint8_t> Performance::toBytes() const {
    std::vector<std::uint8_t> out; out.reserve(byteSize);
    for (const auto& m:messages) out.insert(out.end(),m.bytes.begin(),m.bytes.end());
    return out;
}
std::vector<std::uint8_t> PerformanceBank::toBytes() const {
    std::size_t n=0;
    for (const auto& m:prefixMessages) n+=m.bytes.size();
    for (const auto& p:performances) n+=p.byteSize;
    for (const auto& m:trailingMessages) n+=m.bytes.size();
    std::vector<std::uint8_t> out; out.reserve(n);
    auto append=[&out](const SysExMessage& m){out.insert(out.end(),m.bytes.begin(),m.bytes.end());};
    for (const auto& m:prefixMessages) append(m);
    for (const auto& p:performances) { auto b=p.toBytes(); out.insert(out.end(),b.begin(),b.end()); }
    for (const auto& m:trailingMessages) append(m);
    return out;
}
std::vector<SysExMessage> splitSysEx(const std::vector<std::uint8_t>& data) {
    std::vector<SysExMessage> out; std::size_t pos=0;
    while(pos<data.size()) {
        if(data[pos]!=0xF0){++pos;continue;}
        auto end=std::find(data.begin()+static_cast<std::ptrdiff_t>(pos+1),data.end(),0xF7);
        if(end==data.end()) break;
        auto ei=static_cast<std::size_t>(end-data.begin());
        SysExMessage m; m.streamOffset=pos;
        m.bytes.assign(data.begin()+static_cast<std::ptrdiff_t>(pos),end+1);
        out.push_back(std::move(m)); pos=ei+1;
    }
    return out;
}
bool parsePerformance(const std::vector<SysExMessage>& msgs, Performance& result, bool strict) {
    if(msgs.size()!=7) return false;
    const SysExMessage *header=nullptr,*second=nullptr,*third=nullptr;
    std::array<const SysExMessage*,4> layers{};
    for(const auto& m:msgs) {
        if(!m.isCs1x() || (strict && !m.hasValidCs1xChecksum())) return false;
        auto cmd=m.command(), addr=m.address(), idx=m.index();
        if(cmd==0x2E && (addr==0x60 || addr==0x70)) { if(header) return false; header=&m; }
        else if((cmd==0x15 || cmd==0x17) && (addr==0x60 || addr==0x70)) { if(second) return false; second=&m; }
        else if(cmd==0x09 && (addr==0x60 || addr==0x70)) { if(third) return false; third=&m; }
        else if(cmd==0x29) {
            std::size_t layer=4;
            if(addr==0x60 && idx>=1 && idx<=4) layer=idx-1;
            else if(addr>=0x71 && addr<=0x74) layer=addr-0x71;
            if(layer>=4 || layers[layer]) return false;
            layers[layer]=&m;
        } else return false;
    }
    if(!header || !second || !third ||
       std::any_of(layers.begin(),layers.end(),[](auto p){return p==nullptr;})) return false;
    const auto page=header->address(), slot=header->index();
    if(second->address()!=page || third->address()!=page ||
       second->index()!=slot || third->index()!=slot) return false;
    for(std::size_t i=0;i<4;++i) {
        const auto& m=*layers[i];
        if(page==0x70) {
            if(m.address()!=0x71+i || m.index()!=slot) return false;
        } else if(m.address()!=0x60 || m.index()!=i+1) return false;
    }
    if(header->bytes.size()<17) return false;
    Performance p; p.slot=slot; p.addressPage=page;
    std::copy(header->bytes.begin()+9,header->bytes.begin()+17,p.rawName.begin());
    p.displayName=displayName(p.rawName); p.checksumValid=true;
    for(std::size_t i=0;i<7;++i) {
        p.messages[i]=msgs[i]; p.byteSize+=msgs[i].bytes.size();
        p.checksumValid=p.checksumValid && msgs[i].hasValidCs1xChecksum();
    }
    result=std::move(p); return true;
}
PerformanceBank parsePerformanceBank(const std::vector<SysExMessage>& msgs,bool strict) {
    PerformanceBank bank; std::size_t start=msgs.size();
    for(std::size_t i=0;i<msgs.size();++i)
        if(packetIs(msgs[i],0x2E,0x70) && msgs[i].index()==0){start=i;break;}
    if(start==msgs.size()){bank.prefixMessages=msgs;return bank;}
    bank.prefixMessages.assign(msgs.begin(),msgs.begin()+static_cast<std::ptrdiff_t>(start));
    std::size_t cursor=start;
    for(std::size_t slot=0;slot<128;++slot) {
        if(cursor+7>msgs.size()) break;
        std::vector<SysExMessage> group(msgs.begin()+static_cast<std::ptrdiff_t>(cursor),
                                        msgs.begin()+static_cast<std::ptrdiff_t>(cursor+7));
        Performance p;
        if(!parsePerformance(group,p,strict) || p.slot!=slot || p.addressPage!=0x70) break;
        if(!p.checksumValid) ++bank.checksumFailures;
        bank.performances.push_back(std::move(p)); cursor+=7;
    }
    bank.trailingMessages.assign(msgs.begin()+static_cast<std::ptrdiff_t>(cursor),msgs.end());
    bank.complete=bank.performances.size()==128 && bank.checksumFailures==0;
    return bank;
}
} // namespace cs1x
