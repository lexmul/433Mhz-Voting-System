#include "Scoreboard.h"
#include <cstring>
#include <algorithm>
#include <cstdio>

namespace {
// Minimal PNG encoder using one fixed-Huffman DEFLATE block, with LZ77 matches.
// Produces the same RGB PNG format and protocol header as the existing frames.
uint32_t crc32(const uint8_t* p,size_t n) {
    uint32_t c=0xffffffffu;
    while(n--) { c^=*p++; for(int i=0;i<8;++i) c=(c>>1)^((0u-(c&1u))&0xedb88320u); }
    return ~c;
}
void be32(uint8_t* p,uint32_t v) { for(int i=0;i<4;++i) p[i]=static_cast<uint8_t>(v>>(24-8*i)); }
void le32(uint8_t* p,uint32_t v) { for(int i=0;i<4;++i) p[i]=static_cast<uint8_t>(v>>(8*i)); }
size_t chunk(uint8_t* out,const char* name,const uint8_t* data,size_t n) {
    be32(out,n); memcpy(out+4,name,4); if(n) memcpy(out+8,data,n);
    be32(out+8+n,crc32(out+4,n+4)); return n+12;
}
struct Bits {
    uint8_t* out; size_t len=0; uint32_t bits=0; unsigned used=0;
    explicit Bits(uint8_t* destination):out(destination) {}
    void put(unsigned value,unsigned n) {
        bits|=static_cast<uint32_t>(value)<<used; used+=n;
        while(used>=8) { out[len++]=static_cast<uint8_t>(bits); bits>>=8; used-=8; }
    }
    void code(unsigned value,unsigned n) {
        unsigned r=0; for(unsigned i=0;i<n;++i) r=(r<<1)|((value>>i)&1); put(r,n);
    }
    void symbol(unsigned s) {
        if(s<144) code(0x30+s,8); else if(s<256) code(0x190+s-144,9);
        else if(s<280) code(s-256,7); else code(0xc0+s-280,8);
    }
    void finish(){ if(used) put(0,8-used); }
};
constexpr unsigned lengthBase[]={3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31,35,43,51,59,67,83,99,115,131,163,195,227,258};
constexpr unsigned lengthExtra[]={0,0,0,0,0,0,0,0,1,1,1,1,2,2,2,2,3,3,3,3,4,4,4,4,5,5,5,5,0};
constexpr unsigned distBase[]={1,2,3,4,5,7,9,13,17,25,33,49,65,97,129,193,257};
constexpr unsigned distExtra[]={0,0,0,0,1,1,2,2,3,3,4,4,5,5,6,6,7};
void match(Bits& b,unsigned len,unsigned dist) {
    unsigned l=0,d=0;
    while(l<28&&lengthBase[l+1]<=len) ++l;
    while(d<16&&distBase[d+1]<=dist) ++d;
    b.symbol(257+l); b.put(len-lengthBase[l],lengthExtra[l]);
    b.code(d,5); b.put(dist-distBase[d],distExtra[d]);
}
size_t deflate(const uint8_t* raw,size_t n,uint8_t* out) {
    out[0]=0x78; out[1]=0x01; Bits b{out+2}; b.put(3,3);
    for(size_t i=0;i<n;) {
        unsigned best=0,dist=0;
        const unsigned limit=static_cast<unsigned>(std::min<size_t>(258,n-i));
        for(unsigned d=1;d<=std::min<size_t>(i,256)&&best<limit;++d) {
            if(raw[i]!=raw[i-d]) continue;
            unsigned k=1; while(k<limit&&raw[i+k]==raw[i+k-d]) ++k;
            if(k>best&&k>=3){best=k;dist=d;}
        }
        if(best>=3){match(b,best,dist);i+=best;} else b.symbol(raw[i++]);
    }
    b.symbol(256); b.finish();
    uint32_t a=1,s=0; for(size_t i=0;i<n;++i){a=(a+raw[i])%65521;s=(s+a)%65521;}
    be32(out+2+b.len,(s<<16)|a); return b.len+6;
}
constexpr uint8_t digits5x7[10][7]={
    {14,17,19,21,25,17,14},{4,12,4,4,4,4,14},{14,17,1,2,4,8,31},
    {30,1,1,14,1,1,30},{2,6,10,18,31,2,2},{31,16,16,30,1,1,30},
    {14,16,16,30,17,17,14},{31,1,2,4,8,8,8},{14,17,17,14,17,17,14},
    {14,17,17,15,1,1,14}};
}
void Scoreboard::pixel(int x,int y,uint32_t c) {
    if(x<0||x>=64||y<0||y>=16) return;
    auto* p=raw_+y*193+1+x*3;
    p[0]=c>>16; p[1]=c>>8; p[2]=c;
}
void Scoreboard::digits(unsigned n,int center,uint32_t color,bool twoDigits) {
    const bool two=twoDigits||n>=10;
    const int left=center-(two?5:2);
    for(unsigned i=0;i<(two?2u:1u);++i){
        unsigned d=two&&i==0?n/10:n%10;
        for(int y=0;y<7;++y) for(int x=0;x<5;++x)
            if(digits5x7[d][y]&(1<<(4-x))) pixel(left+6*i+x,y,color);
    }
}
ledframes::Frame Scoreboard::render(uint8_t green,uint8_t red,uint8_t seconds) {
    memset(raw_,0,sizeof(raw_));
    digits(green,7,0x00ff38,false);
    digits(seconds,31,seconds<=5?0xffb020:0xffffff,true);
    digits(red,56,0xff3030,false);
    // Two independent 20-segment bars, both fill left to right.
    for(int i=0;i<20;++i) for(int x=0;x<2;++x) {
        for(int y=9;y<=11;++y) pixel(2+i*3+x,y,i<green?0x00ff38:0x001d08);
        for(int y=13;y<=15;++y) pixel(2+i*3+x,y,i<red?0xff2020:0x230505);
    }
    return {packet_,encode(),0};
}
size_t Scoreboard::encode() {
    // Worst case fixed-Huffman literals < 3500 bytes; 4096-byte buffers suffice.
    uint8_t compressed[RawSize*9/8+16];
    const size_t n=deflate(raw_,sizeof(raw_),compressed);
    const uint8_t sig[]={137,80,78,71,13,10,26,10};
    uint8_t ihdr[13]={0,0,0,64,0,0,0,16,8,2,0,0,0};
    size_t off=15; memcpy(packet_+off,sig,8); off+=8;
    off+=chunk(packet_+off,"IHDR",ihdr,sizeof(ihdr));
    off+=chunk(packet_+off,"IDAT",compressed,n);
    off+=chunk(packet_+off,"IEND",nullptr,0);
    packet_[0]=off;packet_[1]=off>>8;packet_[2]=2;packet_[3]=packet_[4]=0;
    le32(packet_+5,off-15);le32(packet_+9,crc32(packet_+15,off-15));
    packet_[13]=0;packet_[14]=0x65;
    return off;
}

namespace {
// 5x7 capital font. Long lines use a condensed four-column version.
constexpr uint8_t letters[26][7]={
 {14,17,17,31,17,17,17},{30,17,17,30,17,17,30},{14,17,16,16,16,17,14},
 {30,17,17,17,17,17,30},{31,16,16,30,16,16,31},{31,16,16,30,16,16,16},
 {14,17,16,23,17,17,15},{17,17,17,31,17,17,17},{14,4,4,4,4,4,14},
 {7,2,2,2,18,18,12},{17,18,20,24,20,18,17},{16,16,16,16,16,16,31},
 {17,27,21,21,17,17,17},{17,25,25,21,19,19,17},{14,17,17,17,17,17,14},
 {30,17,17,30,16,16,16},{14,17,17,17,21,18,13},{30,17,17,30,20,18,17},
 {15,16,16,14,1,1,30},{31,4,4,4,4,4,4},{17,17,17,17,17,17,14},
 {17,17,17,17,17,10,4},{17,17,17,21,21,21,10},{17,17,10,4,10,17,17},
 {17,17,10,4,4,4,4},{31,1,2,4,8,16,31}};
uint8_t glyph(char c,int y){
 if(c>='0'&&c<='9')return digits5x7[c-'0'][y];
 if(c>='A'&&c<='Z')return letters[c-'A'][y];
 if(c=='-')return y==3?31:0;
 if(c==':')return y==2||y==5?4:0;
 if(c=='.')return y==6?4:0;
 if(c=='!')return y<5||y==6?4:0;
 if(c=='/')return static_cast<uint8_t>(1<<(y*4/6));
 return 0;
}
}
void Scoreboard::text(const char* s,int y,uint32_t color){
 const int n=static_cast<int>(strlen(s));
 const int w=n>10?4:5, stride=w+1, left=(64-(n*stride-1))/2;
 for(int i=0;i<n;++i)for(int j=0;j<7;++j){
  const uint8_t row=glyph(s[i],j);
  for(int x=0;x<w;++x){
   // Preserve the outer strokes when reducing 5 columns to 4.
   bool on=w==5?(row&(1<<(4-x))): (x==0?(row&16):x==1?(row&12):x==2?(row&2):(row&1));
   if(on)pixel(left+i*stride+x,y+j,color);
  }
 }
}
ledframes::Frame Scoreboard::game(const BangerRound::State&s){
 using P=BangerRound::Phase;using G=BangerRound::Game;
 memset(raw_,0,sizeof(raw_));
 char top[24]={},bottom[24]={};uint32_t color=0xffd020;
 switch(s.phase){
 case P::Countdown: snprintf(top,sizeof(top),"VOTING IN");snprintf(bottom,sizeof(bottom),"%u",s.seconds);color=0x00ddff;break;
 case P::TieIntro:
  if(s.game==G::Reaction){strcpy(top,"REACTION");strcpy(bottom,"A ON GO!");}
  else if(s.game==G::Match){strcpy(top,"MATCH KEY");strcpy(bottom,"PRESS A B C");}
  else {strcpy(top,"MEMORY");strcpy(bottom,"LEARN CODE");}break;
 case P::ReactionWait:strcpy(top,"WAIT...");strcpy(bottom,"DO NOT PRESS");color=0xff6500;break;
 case P::ReactionGo:strcpy(top,"GO! PRESS A");snprintf(bottom,sizeof(bottom),"%u SEC",s.seconds);color=0x00ff38;break;
 case P::Match:snprintf(top,sizeof(top),"%u/5  %c  %uS",s.challenge,s.target,s.seconds);break;
 case P::MemoryShow:snprintf(top,sizeof(top),"MEMORIZE %u",s.seconds);snprintf(bottom,sizeof(bottom),"%c %c %c %c",BangerRound::symbol(s.code,0),BangerRound::symbol(s.code,1),BangerRound::symbol(s.code,2),BangerRound::symbol(s.code,3));color=0x00ddff;break;
 case P::MemoryPlay:snprintf(top,sizeof(top),"ENTER CODE %u",s.seconds);break;
 case P::Draw:strcpy(top,"NO VOTES");strcpy(bottom,"PRESS C");break;
 default:break;
 }
 text(top,0,color);
 if(s.phase==P::Match||s.phase==P::MemoryPlay){
  // Score row: each team has its own colored point counter.
  for(int i=0;i<2;++i){unsigned val=i?s.redPoints:s.greenPoints;int center=i?48:15;uint32_t c=i?0xff3030:0x00ff38;
   int left=center-5;for(int j=0;j<2;++j){unsigned d=j?val%10:val/10;for(int y=0;y<7;++y)for(int x=0;x<5;++x)if(digits5x7[d][y]&(1<<(4-x)))pixel(left+6*j+x,9+y,c);}}
  pixel(31,11,0xffffff);pixel(31,13,0xffffff);
 }else text(bottom,9,s.phase==P::MemoryShow?0xffffff:color);
 return {packet_,encode(),0};
}
ledframes::Frame Scoreboard::teamWin(bool green){
 memset(raw_,0,sizeof(raw_));uint32_t color=green?0x00ff38:0xff3030;
 text(green?"TEAM BANGER":"TEAM NO-",0,color);
 text(green?"WINS!":"BANGER WINS",9,color);
 return {packet_,encode(),2500};
}
ledframes::Frame Scoreboard::selected(uint32_t fob){
 memset(raw_,0,sizeof(raw_));char id[16];snprintf(id,sizeof(id),"0X%05lX",static_cast<unsigned long>(fob));
 text("SELECTED",0,0xffd020);text(id,9,0xffffff);return {packet_,encode(),0};
}
