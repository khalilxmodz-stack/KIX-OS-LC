#include "auth.hpp"
#include "filesystem.hpp"
#include "keyboard.hpp"
#include "console.hpp"

namespace {
typedef unsigned char u8;
typedef unsigned int u32;
typedef unsigned long long u64;
const u32 PBKDF2_ROUNDS = 4096u;
char username_value[16] = "Guest";
u8 salt_value[16] = {};
u8 digest_value[32] = {};
bool password_ready = false;
bool boot_lock = false;

const u32 sha_k[64] = {
 0x428A2F98u,0x71374491u,0xB5C0FBCFu,0xE9B5DBA5u,0x3956C25Bu,0x59F111F1u,0x923F82A4u,0xAB1C5ED5u,
 0xD807AA98u,0x12835B01u,0x243185BEu,0x550C7DC3u,0x72BE5D74u,0x80DEB1FEu,0x9BDC06A7u,0xC19BF174u,
 0xE49B69C1u,0xEFBE4786u,0x0FC19DC6u,0x240CA1CCu,0x2DE92C6Fu,0x4A7484AAu,0x5CB0A9DCu,0x76F988DAu,
 0x983E5152u,0xA831C66Du,0xB00327C8u,0xBF597FC7u,0xC6E00BF3u,0xD5A79147u,0x06CA6351u,0x14292967u,
 0x27B70A85u,0x2E1B2138u,0x4D2C6DFCu,0x53380D13u,0x650A7354u,0x766A0ABBu,0x81C2C92Eu,0x92722C85u,
 0xA2BFE8A1u,0xA81A664Bu,0xC24B8B70u,0xC76C51A3u,0xD192E819u,0xD6990624u,0xF40E3585u,0x106AA070u,
 0x19A4C116u,0x1E376C08u,0x2748774Cu,0x34B0BCB5u,0x391C0CB3u,0x4ED8AA4Au,0x5B9CCA4Fu,0x682E6FF3u,
 0x748F82EEu,0x78A5636Fu,0x84C87814u,0x8CC70208u,0x90BEFFFAu,0xA4506CEBu,0xBEF9A3F7u,0xC67178F2u
};
u32 rotr(u32 x,u32 n){return (x>>n)|(x<<(32u-n));}
struct ShaState {u32 h[8];u8 block[64];u32 used;u64 total;};
void sha_init(ShaState& s){
 const u32 initial[8]={0x6A09E667u,0xBB67AE85u,0x3C6EF372u,0xA54FF53Au,0x510E527Fu,0x9B05688Cu,0x1F83D9ABu,0x5BE0CD19u};
 for(u32 i=0;i<8u;++i)s.h[i]=initial[i];s.used=0;s.total=0;
}
void sha_transform(ShaState& s,const u8* b){
 u32 w[64];
 for(u32 i=0;i<16u;++i)w[i]=((u32)b[i*4u]<<24)|((u32)b[i*4u+1u]<<16)|((u32)b[i*4u+2u]<<8)|b[i*4u+3u];
 for(u32 i=16u;i<64u;++i){u32 a=rotr(w[i-15u],7)^rotr(w[i-15u],18)^(w[i-15u]>>3);u32 z=rotr(w[i-2u],17)^rotr(w[i-2u],19)^(w[i-2u]>>10);w[i]=w[i-16u]+a+w[i-7u]+z;}
 u32 a=s.h[0],b0=s.h[1],c=s.h[2],d=s.h[3],e=s.h[4],f=s.h[5],g=s.h[6],h=s.h[7];
 for(u32 i=0;i<64u;++i){u32 s1=rotr(e,6)^rotr(e,11)^rotr(e,25);u32 ch=(e&f)^(~e&g);u32 t1=h+s1+ch+sha_k[i]+w[i];u32 s0=rotr(a,2)^rotr(a,13)^rotr(a,22);u32 maj=(a&b0)^(a&c)^(b0&c);u32 t2=s0+maj;h=g;g=f;f=e;e=d+t1;d=c;c=b0;b0=a;a=t1+t2;}
 s.h[0]+=a;s.h[1]+=b0;s.h[2]+=c;s.h[3]+=d;s.h[4]+=e;s.h[5]+=f;s.h[6]+=g;s.h[7]+=h;
}
void sha_update(ShaState& s,const u8* data,u32 length){
 s.total+=length;
 for(u32 i=0;i<length;++i){s.block[s.used++]=data[i];if(s.used==64u){sha_transform(s,s.block);s.used=0;}}
}
void sha_finish(ShaState& s,u8 out[32]){
 const u64 bits=s.total*8u;s.block[s.used++]=0x80u;
 if(s.used>56u){while(s.used<64u)s.block[s.used++]=0;sha_transform(s,s.block);s.used=0;}
 while(s.used<56u)s.block[s.used++]=0;
 for(i32 i=7;i>=0;--i)s.block[s.used++]=(u8)(bits>>((u32)i*8u));
 sha_transform(s,s.block);
 for(u32 i=0;i<8u;++i){out[i*4u]=(u8)(s.h[i]>>24);out[i*4u+1u]=(u8)(s.h[i]>>16);out[i*4u+2u]=(u8)(s.h[i]>>8);out[i*4u+3u]=(u8)s.h[i];}
}
void hmac_sha256(const u8* key,u32 key_len,const u8* data,u32 data_len,u8 out[32]){
 u8 k[64]={},inner[32],ipad[64],opad[64];
 if(key_len>64u){ShaState hs;sha_init(hs);sha_update(hs,key,key_len);sha_finish(hs,k);}else for(u32 i=0;i<key_len;++i)k[i]=key[i];
 for(u32 i=0;i<64u;++i){ipad[i]=k[i]^0x36u;opad[i]=k[i]^0x5Cu;}
 ShaState a;sha_init(a);sha_update(a,ipad,64u);sha_update(a,data,data_len);sha_finish(a,inner);
 ShaState b;sha_init(b);sha_update(b,opad,64u);sha_update(b,inner,32u);sha_finish(b,out);
}
void derive_key(const char* password,const u8 salt[16],u8 out[32]){
 u8 first[20],u[32],t[32];
 for(u32 i=0;i<16u;++i)first[i]=salt[i];
 first[16]=0;first[17]=0;first[18]=0;first[19]=1;
 u32 n=0;while(password[n]&&n<32u)++n;
 hmac_sha256((const u8*)password,n,first,20u,u);
 for(u32 i=0;i<32u;++i)t[i]=u[i];
 for(u32 round=1u;round<PBKDF2_ROUNDS;++round){hmac_sha256((const u8*)password,n,u,32u,u);for(u32 i=0;i<32u;++i)t[i]^=u[i];}
 for(u32 i=0;i<32u;++i)out[i]=t[i];
}
char hex_digit(u8 v){return v<10u?(char)('0'+v):(char)('A'+v-10u);}
i32 hex_value(char c){if(c>='0'&&c<='9')return c-'0';if(c>='A'&&c<='F')return c-'A'+10;if(c>='a'&&c<='f')return c-'a'+10;return -1;}
void bytes_to_hex(const u8* src,u32 n,char* dst){for(u32 i=0;i<n;++i){dst[i*2u]=hex_digit(src[i]>>4);dst[i*2u+1u]=hex_digit(src[i]&15u);}dst[n*2u]='\0';}
bool hex_to_bytes(const char* src,u8* dst,u32 n){for(u32 i=0;i<n;++i){i32 a=hex_value(src[i*2u]),b=hex_value(src[i*2u+1u]);if(a<0||b<0)return false;dst[i]=(u8)((a<<4)|b);}return src[n*2u]=='\0';}
void copy_string(char* d,u32 cap,const char* s){u32 i=0;if(cap){while(s&&s[i]&&i+1u<cap){d[i]=s[i];++i;}d[i]='\0';}}
bool valid_username(const char* name){if(!name||!*name)return false;u32 n=0;for(;name[n];++n){char c=name[n];if(n>=15u)return false;if(!((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='_'||c=='-'))return false;}return true;}
void random_salt(u8 out[16]){
 u32 a=0,b=0;asm volatile("rdtsc":"=a"(a),"=d"(b));
 u32 x=a^(b*0x9E3779B9u)^0xA5C31E27u;
 for(u32 i=0;i<16u;++i){x^=x<<13;x^=x>>17;x^=x<<5;out[i]=(u8)(x>>((i&3u)*8u));}
}
bool save_config(){
 if(!filesystem_ready())return false;
 char file[160],salt_hex[33],hash_hex[65];
 bytes_to_hex(salt_value,16u,salt_hex);bytes_to_hex(digest_value,32u,hash_hex);
 u32 n=0;
 const char* magic="KIXAUTH1\n";
 while(*magic)file[n++]=*magic++;
 for(u32 i=0;username_value[i];++i)file[n++]=username_value[i];
 file[n++]='\n';file[n++]=boot_lock?'1':'0';file[n++]='\n';
 for(u32 i=0;salt_hex[i];++i)file[n++]=salt_hex[i];file[n++]='\n';
 for(u32 i=0;hash_hex[i];++i)file[n++]=hash_hex[i];file[n++]='\n';
 return filesystem_write_file("/KIXAUTH.CFG",file,n);
}
bool read_line(const char*& p,char* out,u32 cap){u32 n=0;if(!p||!cap)return false;while(*p&&*p!='\n'){if(n+1u>=cap)return false;out[n++]=*p++;}if(*p!='\n')return false;++p;out[n]='\0';return true;}
bool get_password(char* out,u32 cap,const char* prompt,bool allow_cancel){
 console_write(prompt);u32 n=0;
 for(;;){int key=keyboard_get_key();if(key=='\n'){out[n]='\0';console_put_char('\n');return true;}
  if(key==27&&allow_cancel){out[0]='\0';console_put_char('\n');return false;}
  if(key=='\b'){if(n){--n;out[n]='\0';console_backspace();}continue;}
  if(key>=32&&key<=126&&n+1u<cap){out[n++]=(char)key;out[n]='\0';console_put_char('*');}
 }
}
bool verify_password(const char* password){if(!password_ready)return true;u8 candidate[32];derive_key(password,salt_value,candidate);u8 diff=0;for(u32 i=0;i<32u;++i)diff|=candidate[i]^digest_value[i];return diff==0;}
bool unlock_loop(bool allow_cancel){
 if(!password_ready){console_write_line("KIX authentication: no password is configured.");return true;}
 char input[33];
 for(;;){if(!get_password(input,sizeof(input),"Password: ",allow_cancel))return false;
  if(verify_password(input)){for(u32 i=0;i<sizeof(input);++i)input[i]=0;console_write_line("Unlocked.");return true;}
  for(u32 i=0;i<sizeof(input);++i)input[i]=0;
  console_write_line("Incorrect password. Try again.");
 }
}
}

void auth_init(){
 copy_string(username_value,sizeof(username_value),"Guest");password_ready=false;boot_lock=false;
 for(u32 i=0;i<16u;++i)salt_value[i]=0;for(u32 i=0;i<32u;++i)digest_value[i]=0;
 if(!filesystem_ready())return;
 char file[192],line[80];u32 bytes=0;
 if(!filesystem_read_file("/KIXAUTH.CFG",file,sizeof(file),&bytes))return;
 const char* p=file;
 if(!read_line(p,line,sizeof(line))||line[0]!='K'||line[1]!='I'||line[2]!='X')return;
 if(!read_line(p,line,sizeof(line))||!valid_username(line))return;
 copy_string(username_value,sizeof(username_value),line);
 if(!read_line(p,line,sizeof(line)))return;boot_lock=line[0]=='1'&&line[1]=='\0';
 if(!read_line(p,line,sizeof(line))||!hex_to_bytes(line,salt_value,16u))return;
 if(!read_line(p,line,sizeof(line))||!hex_to_bytes(line,digest_value,32u))return;
 u8 any=0;for(u32 i=0;i<32u;++i)any|=digest_value[i];password_ready=any!=0;
 if(boot_lock&&!password_ready)boot_lock=false;
}
const char* auth_username(){return username_value;}
bool auth_password_configured(){return password_ready;}
bool auth_boot_lock_enabled(){return boot_lock;}
bool auth_set_username(const char* name){
 if(!valid_username(name)){console_write_line("Username: use 1-15 letters, digits, '_' or '-'.");return false;}
 char old[16];copy_string(old,sizeof(old),username_value);copy_string(username_value,sizeof(username_value),name);
 if(save_config())return true;copy_string(username_value,sizeof(username_value),old);
 console_write_line("Username: settings could not be saved (check FAT32 mount).");return false;
}
bool auth_set_password_interactive(){
 if(!filesystem_ready()){console_write_line("Password: a mounted FAT32 volume is required to save account settings.");return false;}
 char first[33],second[33];
 if(!get_password(first,sizeof(first),"New password (8-32 chars): ",true))return false;
 u32 n=0;while(first[n]&&n<33u)++n;
 if(n<8u){for(u32 i=0;i<sizeof(first);++i)first[i]=0;console_write_line("Password must contain at least 8 characters.");return false;}
 if(n>32u){for(u32 i=0;i<sizeof(first);++i)first[i]=0;console_write_line("Password is too long.");return false;}
 if(!get_password(second,sizeof(second),"Repeat password: ",true)){for(u32 i=0;i<sizeof(first);++i)first[i]=0;return false;}
 u32 second_length=0;while(second[second_length]&&second_length<33u)++second_length;
 u8 diff=(u8)(second_length==n?0u:1u);
 if(second_length==n)for(u32 i=0;i<n;++i)diff|=(u8)first[i]^(u8)second[i];
 if(diff){for(u32 i=0;i<sizeof(first);++i){first[i]=0;second[i]=0;}console_write_line("Passwords do not match.");return false;}
 u8 old_salt[16],old_hash[32];for(u32 i=0;i<16u;++i)old_salt[i]=salt_value[i];for(u32 i=0;i<32u;++i)old_hash[i]=digest_value[i];
 random_salt(salt_value);derive_key(first,salt_value,digest_value);password_ready=true;
 for(u32 i=0;i<sizeof(first);++i){first[i]=0;second[i]=0;}
 if(!save_config()){for(u32 i=0;i<16u;++i)salt_value[i]=old_salt[i];for(u32 i=0;i<32u;++i)digest_value[i]=old_hash[i];password_ready=false;for(u32 i=0;i<32u;++i)password_ready|=digest_value[i]!=0;console_write_line("Password: could not save account settings.");return false;}
 console_write_line("Password configured. A salted PBKDF2-HMAC-SHA256 verifier was saved.");
 return true;
}
bool auth_lock(){return unlock_loop(true);}
bool auth_boot_unlock(){return unlock_loop(false);}
bool auth_set_boot_lock(bool enabled){
 if(enabled&&!password_ready){console_write_line("Set a password first with 'passwd'.");return false;}
 const bool old=boot_lock;boot_lock=enabled;
 if(!save_config()){boot_lock=old;console_write_line("Authentication: failed to save settings.");return false;}
 return true;
}
