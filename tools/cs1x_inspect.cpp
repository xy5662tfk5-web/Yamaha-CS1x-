#include "cs1x/sysex.hpp"
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <vector>
namespace {
std::vector<std::uint8_t> read(const std::string& path){
    std::ifstream in(path,std::ios::binary);if(!in)throw std::runtime_error("Cannot open "+path);
    std::vector<std::uint8_t> b;for(std::istreambuf_iterator<char> i(in),e;i!=e;++i)b.push_back(static_cast<std::uint8_t>(static_cast<unsigned char>(*i)));
    if(in.bad())throw std::runtime_error("Read error "+path);return b;
}
void print(const cs1x::Performance& p){std::cout<<"slot="<<unsigned(p.slot)<<" name=\""<<p.displayName<<"\" bytes="<<p.byteSize<<" checksum="<<(p.checksumValid?"valid":"INVALID")<<'\n';}
}
int main(int argc,char** argv){
    if(argc<2||argc>3){std::cerr<<"Usage: cs1x_inspect <file.syx|file.bank> [--allow-invalid-checksums]\n";return 2;}
    bool allow=argc==3&&std::string(argv[2])=="--allow-invalid-checksums";
    if(argc==3&&!allow){std::cerr<<"Unknown option: "<<argv[2]<<'\n';return 2;}
    try{
        auto raw=read(argv[1]);auto msgs=cs1x::splitSysEx(raw);
        std::cout<<"file="<<argv[1]<<" bytes="<<raw.size()<<" sysex_messages="<<msgs.size()<<'\n';
        auto bank=cs1x::parsePerformanceBank(msgs,!allow);
        if(bank.performances.size()>1||bank.complete){
            std::cout<<"bank_records="<<bank.performances.size()<<" prefix_messages="<<bank.prefixMessages.size()
                     <<" trailing_messages="<<bank.trailingMessages.size()<<" checksum_failures="<<bank.checksumFailures
                     <<" complete="<<(bank.complete?"yes":"no")<<'\n';
            for(const auto& p:bank.performances)print(p);return bank.complete?0:1;
        }
        cs1x::Performance p;if(cs1x::parsePerformance(msgs,p,!allow)){print(p);return p.checksumValid?0:1;}
        std::cerr<<"No complete CS1x Performance or 128-slot bank found.\n";return 1;
    }catch(const std::exception& e){std::cerr<<"cs1x_inspect: "<<e.what()<<'\n';return 2;}
}
