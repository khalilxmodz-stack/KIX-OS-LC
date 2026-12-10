#ifndef KIX_CPP_RUNTIME_HPP
#define KIX_CPP_RUNTIME_HPP
#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wmisleading-indentation"
#endif
#include "kix_program.h"
/* Small freestanding C++ runtime for one-translation-unit Ring 3 applications. */
namespace kix {
static const KixProgramAPI* runtime_api=0;
inline void initialize(const KixProgramAPI* api){runtime_api=api;}
inline const KixProgramAPI* api(){return runtime_api;}
inline void* allocate(unsigned int size){return runtime_api&&runtime_api->alloc?runtime_api->alloc(size?size:1u):0;}
inline void release(void* p){if(p&&runtime_api&&runtime_api->free)runtime_api->free(p);}
inline void print(const char* text){if(runtime_api&&runtime_api->puts)runtime_api->puts(text);}
inline void print_line(const char* text){print(text);print("\n");}
inline void put_char(char value){if(runtime_api&&runtime_api->putc)runtime_api->putc(value);}
inline void print_unsigned(unsigned int value){
 char digits[10];unsigned int count=0;
 if(!value){put_char('0');return;}
 while(value&&count<sizeof(digits)){digits[count++]=(char)('0'+value%10u);value/=10u;}
 while(count)put_char(digits[--count]);
}
inline void print_int(int value){
 if(value<0){put_char('-');print_unsigned(0u-(unsigned int)value);}
 else print_unsigned((unsigned int)value);
}
inline void print_hex(unsigned int value){
 static const char digits[]="0123456789ABCDEF";print("0x");
 for(int shift=28;shift>=0;shift-=4)put_char(digits[(value>>(unsigned int)shift)&15u]);
}
inline void sleep(unsigned int ticks){if(runtime_api&&runtime_api->sleep)runtime_api->sleep(ticks);}
template<class T> class Vector {
 T* data_;unsigned int size_,capacity_;
public:
 Vector():data_(0),size_(0),capacity_(0){}
 ~Vector(){clear();kix::release(data_);}
 Vector(const Vector&)=delete;Vector& operator=(const Vector&)=delete;
 bool reserve(unsigned int wanted){
  if(wanted<=capacity_)return true;if(wanted>0x3FFFFFFFu/sizeof(T))return false;
  T* next=(T*)kix::allocate(wanted*(unsigned int)sizeof(T));if(!next)return false;
  for(unsigned int i=0;i<size_;++i)next[i]=data_[i];
  kix::release(data_);data_=next;capacity_=wanted;return true;
 }
 bool push_back(const T& value){
  if(size_==capacity_){
   const unsigned int next=capacity_?capacity_+(capacity_/2u)+1u:4u;
   if(next<capacity_||!reserve(next))return false;
  }
  data_[size_++]=value;return true;
 }
 void pop_back(){if(size_)--size_;}
 void clear(){size_=0;}
 unsigned int size()const{return size_;}
 unsigned int capacity()const{return capacity_;}
 T& operator[](unsigned int i){return data_[i];}
 const T& operator[](unsigned int i)const{return data_[i];}
};
}
/* Use kix::allocate/release explicitly; the target has no hosted global new ABI. */
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif
#endif
