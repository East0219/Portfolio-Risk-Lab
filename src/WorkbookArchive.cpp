#include "WorkbookArchive.hpp"
#include "Language.hpp"
#include <algorithm>
#include <array>
#include <fstream>
#include <stdexcept>
#include <vector>

namespace risktree::xlsx {
namespace {
[[noreturn]] void invalid(){throw std::invalid_argument(tr("Invalid or unsupported XLSX archive"));}
void require(bool condition){if(!condition)invalid();}
std::uint32_t little(std::string_view s,std::size_t p,int count){
    require(p<=s.size() && std::size_t(count)<=s.size()-p);
    std::uint32_t n=0;
    for(int i=0;i<count;++i)n|=std::uint32_t(static_cast<unsigned char>(s[p+i]))<<(8*i);
    return n;
}
class Bits {
public:
    explicit Bits(std::string_view s):data(s){}
    unsigned get(unsigned count){
        require(position+count<=data.size()*8);
        unsigned value=0;
        for(unsigned i=0;i<count;++i,++position)
            value|=((static_cast<unsigned char>(data[position/8])>>(position%8))&1u)<<i;
        return value;
    }
    void align(){position=(position+7)/8*8;}
private:
    std::string_view data;
    std::size_t position=0;
};
// Canonical codes of one length occupy a contiguous range. Symbols within
// each range keep their original order (RFC 1951, section 3.2.2).
class Huffman {
public:
    explicit Huffman(const std::vector<unsigned>& lengths){
        for(auto bits:lengths){require(bits<=15);if(bits)++counts[bits];}
        for(int len=1;len<=15;++len){
            first[len]=(first[len-1]+counts[len-1])*2;
            require(first[len]+counts[len]<=(1u<<len));
            offset[len]=symbols.size();
            for(unsigned symbol=0;symbol<lengths.size();++symbol)
                if(lengths[symbol]==unsigned(len))symbols.push_back(symbol);
        }
    }
    unsigned decode(Bits& input) const {
        unsigned code=0;
        for(int len=1;len<=15;++len){
            code=code*2+input.get(1);
            if(code>=first[len] && code-first[len]<counts[len])
                return symbols[offset[len]+code-first[len]];
        }
        invalid();
    }
private:
    std::array<unsigned,16> counts{},first{},offset{};
    std::vector<unsigned> symbols;
};
std::pair<Huffman,Huffman> alphabets(Bits& bits,unsigned type){
    if(type==1){
        std::vector<unsigned> literals(288,8);
        std::fill(literals.begin()+144,literals.begin()+256,9);
        std::fill(literals.begin()+256,literals.begin()+280,7);
        return {Huffman(literals),Huffman(std::vector<unsigned>(32,5))};
    }
    auto nl=bits.get(5)+257,nd=bits.get(5)+1,nc=bits.get(4)+4;
    require(nl<=286);
    constexpr unsigned order[]={16,17,18,0,8,7,9,6,10,5,11,4,12,3,13,2,14,1,15};
    std::vector<unsigned> codes(19);
    for(unsigned i=0;i<nc;++i)codes[order[i]]=bits.get(3);
    Huffman lengths(codes);
    std::vector<unsigned> all;
    while(all.size()<nl+nd){
        unsigned symbol=lengths.decode(bits);
        if(symbol<=15)all.push_back(symbol);
        else{
            require(symbol!=16 || !all.empty());
            unsigned value=symbol==16 ? all.back() : 0;
            unsigned count=symbol==16 ? bits.get(2)+3 : symbol==17 ? bits.get(3)+3 : bits.get(7)+11;
            require(count<=nl+nd-all.size());all.insert(all.end(),count,value);
        }
    }
    require(all[256]>0);
    return {Huffman({all.begin(),all.begin()+nl}), Huffman({all.begin()+nl,all.end()})};
}
std::string inflate(std::string_view input,std::size_t expected){
    Bits bits(input);
    std::string out;out.reserve(expected);
    bool last=false;
    while(!last){
        last=bits.get(1);
        auto type=bits.get(2);require(type!=3);
        if(type==0){
            bits.align();auto length=bits.get(16);
            require((length^bits.get(16))==65535 && length<=expected-out.size());
            while(length--)out.push_back(static_cast<char>(bits.get(8)));
            continue;
        }
        auto [literal,distance]=alphabets(bits,type);
        while(true){
            auto code=literal.decode(bits);
            if(code==256)break;
            if(code<256){require(out.size()<expected);out.push_back(static_cast<char>(code));continue;}
            require(code<=285);
            constexpr unsigned bases[]={3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31,35,43,51,59,67,83,99,115,131,163,195,227,258};
            unsigned extra=code<265 || code==285 ? 0 : (code-261)/4;
            auto length=bases[code-257]+bits.get(extra);
            auto d=distance.decode(bits);require(d<30);
            auto de=d<4 ? 0 : d/2-1;
            auto back=d<4 ? d+1 : ((2+(d%2))<<de)+1+bits.get(de);
            require(back<=out.size() && length<=expected-out.size());
            while(length--)out.push_back(out[out.size()-back]);
        }
    }
    require(out.size()==expected);return out;
}
std::uint32_t crc32(std::string_view s){
    std::uint32_t crc=0xffffffffu;
    for(unsigned char c:s){
        crc^=c;
        for(int i=0;i<8;++i)crc=(crc>>1)^((0u-(crc&1))&0xedb88320u);
    }
    return ~crc;
}
}
WorkbookArchive::WorkbookArchive(const std::filesystem::path& path){
    auto fileSize=std::filesystem::file_size(path);
    require(fileSize>=22 && fileSize<=16*1024*1024);
    bytes_.resize(fileSize);
    std::ifstream input(path,std::ios::binary);
    require(bool(input.read(bytes_.data(),bytes_.size())));
    std::size_t end=bytes_.size()-22;
    while(little(bytes_,end,4)!=0x06054b50 || end+22+little(bytes_,end+20,2)!=bytes_.size()){
        require(end>0 && bytes_.size()-end<=65557);--end;
    }
    require(little(bytes_,end+4,4)==0);
    auto count=little(bytes_,end+10,2);
    require(count<=2048 && count==little(bytes_,end+8,2));
    std::size_t p=little(bytes_,end+16,4),total=0;
    require(p+little(bytes_,end+12,4)==end);
    for(unsigned i=0;i<count;++i){
        require(little(bytes_,p,4)==0x02014b50);
        require((little(bytes_,p+8,2)&0x41)==0);
        auto nameSize=little(bytes_,p+28,2);
        Entry entry{little(bytes_,p+42,4),little(bytes_,p+20,4),little(bytes_,p+24,4),
            little(bytes_,p+10,2),little(bytes_,p+16,4)};
        require(entry.size<=16*1024*1024 && (total+=entry.size)<=64*1024*1024);
        require(p+46+nameSize<=end && entries_.emplace(bytes_.substr(p+46,nameSize),entry).second);
        p+=46+nameSize+little(bytes_,p+30,2)+little(bytes_,p+32,2);
    }
    require(p==end);
}
std::string WorkbookArchive::read(const std::string& name) const {
    auto it=entries_.find(name);require(it!=entries_.end());
    const auto& e=it->second;
    auto h=e.offset;
    require(little(bytes_,h,4)==0x04034b50 && little(bytes_,h+8,2)==e.method);
    auto n=little(bytes_,h+26,2);
    auto p=h+30+n+little(bytes_,h+28,2);
    require(bytes_.compare(h+30,n,name)==0 && p<=bytes_.size() && e.compressed<=bytes_.size()-p);
    auto data=std::string_view(bytes_).substr(p,e.compressed);
    require(e.method==8 || (e.method==0 && e.size==e.compressed));
    auto result=e.method==8 ? inflate(data,e.size) : std::string(data);
    require(crc32(result)==e.crc);return result;
}
}
