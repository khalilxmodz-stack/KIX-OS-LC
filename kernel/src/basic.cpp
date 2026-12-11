#include "basic.hpp"
#include "console.hpp"
#include "filesystem.hpp"
#include "keyboard.hpp"
#include "types.hpp"

namespace {
const u32 BASIC_MAX_SOURCE=32768u,BASIC_MAX_LINES=256u,BASIC_LINE_BYTES=160u,BASIC_MAX_STEPS=500000u,BASIC_MAX_BLOCK_DEPTH=32u;
const u32 BASIC_ARRAY_ITEMS=64u,BASIC_STRING_BYTES=64u,BASIC_STRING_ARRAY_ITEMS=16u;
const u32 BASIC_MAX_DATA=256u,BASIC_FN_BODY=128u;
struct BasicLine{u32 number;char text[BASIC_LINE_BYTES];};
struct Expression{const char* cursor;const i32* variables;bool valid;};
struct ForFrame{u32 line_index;char variable;i32 limit;i32 step;};
struct BasicFunction{bool defined;char parameter;char body[BASIC_FN_BODY];};
struct BasicData{bool is_string;i32 number;u32 line_number;char text[BASIC_STRING_BYTES];};
struct BasicBlock{u32 line_index;char kind;char variable;};
BasicLine lines[BASIC_MAX_LINES];char source[BASIC_MAX_SOURCE+1u];i32 variables[26];
i32 arrays[26][BASIC_ARRAY_ITEMS];u32 array_sizes[26];char string_variables[26][BASIC_STRING_BYTES];
char string_arrays[26][BASIC_STRING_ARRAY_ITEMS][BASIC_STRING_BYTES];u32 string_array_sizes[26];
BasicFunction user_functions[26];BasicData data_items[BASIC_MAX_DATA];u32 data_count,data_index,function_depth;
ForFrame for_stack[16];u32 for_depth;u32 gosub_stack[16];u32 gosub_depth;
u32 while_stack[16],while_depth,random_state=0x4B495842u;

char upper(char c) { return c >= 'a' && c <= 'z' ? (char)(c - 'a' + 'A') : c; }
bool is_space(char c) { return c == ' ' || c == '\t' || c == '\r'; }
const char* skip_spaces(const char* p) { while (p && is_space(*p)) ++p; return p; }
bool word_equal(const char* p, const char* word) {
    p = skip_spaces(p);
    while (*word && upper(*p) == *word) { ++p; ++word; }
    return !*word && (*p == 0 || is_space(*p) || *p == '=' || *p == ',');
}
const char* after_word(const char* p) {
    p = skip_spaces(p);
    while (*p && !is_space(*p)) ++p;
    return skip_spaces(p);
}
void print_integer(i32 value) {
    char digits[12]; u32 count = 0; bool negative = value < 0;
    u32 magnitude = negative ? (u32)(-(value + 1)) + 1u : (u32)value;
    do { digits[count++] = (char)('0' + magnitude % 10u); magnitude /= 10u; } while (magnitude && count < sizeof(digits));
    if (negative) console_put_char('-');
    while (count) console_put_char(digits[--count]);
}
bool checked_add(i32 a, i32 b, i32* out) {
    if ((b > 0 && a > 2147483647 - b) || (b < 0 && a < (-2147483647 - 1) - b)) return false;
    *out = a + b; return true;
}
bool checked_sub(i32 a, i32 b, i32* out) {
    if ((b > 0 && a < (-2147483647 - 1) + b) || (b < 0 && a > 2147483647 + b)) return false;
    *out = a - b; return true;
}
bool checked_mul(i32 a, i32 b, i32* out) {
    if (!a || !b) { *out = 0; return true; }
    const bool neg = (a < 0) != (b < 0);
    const u32 ua = a < 0 ? (u32)(-(a + 1)) + 1u : (u32)a;
    const u32 ub = b < 0 ? (u32)(-(b + 1)) + 1u : (u32)b;
    const u32 limit = neg ? 2147483648u : 2147483647u;
    if (ub > limit / ua) return false;
    const u32 product = ua * ub;
    *out = neg ? (product == 2147483648u ? (-2147483647 - 1) : -(i32)product) : (i32)product;
    return true;
}
void skip_expression_spaces(Expression& e) { while (*e.cursor == ' ' || *e.cursor == '\t') ++e.cursor; }
i32 parse_expression_sum(Expression& e);
bool parse_string_expression(const char** cursor,char* output,u32 capacity);
i32 integer_sqrt(i32 value){
 if(value<0)return 0;u32 n=(u32)value,root=0u,bit=1u<<30;
 while(bit>n)bit>>=2;while(bit){if(n>=root+bit){n-=root+bit;root=(root>>1)+bit;}else root>>=1;bit>>=2;}return(i32)root;
}
i32 parse_expression_atom(Expression& e){
 skip_expression_spaces(e);bool negative=false;
 if(*e.cursor=='+'||*e.cursor=='-'){negative=*e.cursor=='-';++e.cursor;skip_expression_spaces(e);}
 i32 value=0;
 if(*e.cursor=='('){
  ++e.cursor;value=parse_expression_sum(e);skip_expression_spaces(e);
  if(*e.cursor!=')')e.valid=false;else ++e.cursor;
 }else if(upper(*e.cursor)>='A'&&upper(*e.cursor)<='Z'){
  char name[8]={0};u32 length=0;
  while(upper(*e.cursor)>='A'&&upper(*e.cursor)<='Z'){
   if(length+1u>=sizeof(name)){e.valid=false;return 0;}
   name[length++]=upper(*e.cursor++);
  }
  skip_expression_spaces(e);
  if(*e.cursor=='('){
   ++e.cursor;
   if(length==5u&&name[0]=='I'&&name[1]=='N'&&name[2]=='S'&&name[3]=='T'&&name[4]=='R'){
    char text[BASIC_STRING_BYTES],needle[BASIC_STRING_BYTES];const char* p=e.cursor;
    if(!parse_string_expression(&p,text,sizeof(text))){e.valid=false;return 0;}
    p=skip_spaces(p);if(*p++!=','){e.valid=false;return 0;}
    if(!parse_string_expression(&p,needle,sizeof(needle))){e.valid=false;return 0;}
    p=skip_spaces(p);if(*p++!=')'){e.valid=false;return 0;}
    u32 text_length=0,needle_length=0;while(text[text_length])++text_length;while(needle[needle_length])++needle_length;
    value=0;if(!needle_length)value=1;
    else for(u32 i=0;i+needle_length<=text_length;++i){u32 j=0;while(j<needle_length&&text[i+j]==needle[j])++j;if(j==needle_length){value=(i32)(i+1u);break;}}
    e.cursor=p;
   }else if(length==3u&&((name[0]=='L'&&name[1]=='E'&&name[2]=='N')||
                   (name[0]=='A'&&name[1]=='S'&&name[2]=='C')||
                   (name[0]=='V'&&name[1]=='A'&&name[2]=='L'))){
    char text[BASIC_STRING_BYTES];
    if(!parse_string_expression(&e.cursor,text,sizeof(text))){e.valid=false;return 0;}
    skip_expression_spaces(e);if(*e.cursor!=')'){e.valid=false;return 0;}++e.cursor;
    if(name[0]=='L'){u32 n=0;while(text[n])++n;value=(i32)n;}
    else if(name[0]=='A')value=(unsigned char)text[0];
    else{
     const char* q=text;bool neg=false;if(*q=='+'||*q=='-'){neg=*q=='-';++q;}
     if(*q<'0'||*q>'9'){e.valid=false;return 0;}
     u32 n=0,limit=neg?2147483648u:2147483647u;
     while(*q>='0'&&*q<='9'){u32 d=(u32)(*q++-'0');if(n>(limit-d)/10u){e.valid=false;return 0;}n=n*10u+d;}
     if(*skip_spaces(q)){e.valid=false;return 0;}
     value=neg?(n==2147483648u?(-2147483647-1):-(i32)n):(i32)n;
    }
   }else{
    const i32 first=parse_expression_sum(e);if(!e.valid)return 0;skip_expression_spaces(e);
    if(length==1u){
     if(*e.cursor!=')'){e.valid=false;return 0;}++e.cursor;
     const u32 slot=(u32)(name[0]-'A'),index=first<0?BASIC_ARRAY_ITEMS:(u32)first;
     if(!array_sizes[slot]||index>=array_sizes[slot]){e.valid=false;return 0;}
     value=arrays[slot][index];
    }else if(length==3u&&name[0]=='M'&&(name[1]=='I'||name[1]=='A')&&(name[2]=='N'||name[2]=='X')){
     if(*e.cursor!=','){e.valid=false;return 0;}++e.cursor;
     const i32 second=parse_expression_sum(e);skip_expression_spaces(e);
     if(!e.valid||*e.cursor!=')'){e.valid=false;return 0;}++e.cursor;
     value=name[2]=='N'?(first<second?first:second):(first>second?first:second);
    }else if(length==3u&&name[0]=='F'&&name[1]=='N'&&name[2]>='A'&&name[2]<='Z'){
     const u32 fn_index=(u32)(name[2]-'A');
     if(*e.cursor!=')'||!user_functions[fn_index].defined||function_depth>=8u){e.valid=false;return 0;}
     ++e.cursor;const BasicFunction& fn=user_functions[fn_index];i32 local_variables[26];
     for(u32 i=0;i<26u;++i)local_variables[i]=e.variables[i];
     local_variables[(u32)(fn.parameter-'A')]=first;
     Expression inner={fn.body,local_variables,true};++function_depth;
     value=parse_expression_sum(inner);skip_expression_spaces(inner);--function_depth;
     if(!inner.valid||*inner.cursor){e.valid=false;return 0;}
    }else{
     if(*e.cursor!=')'){e.valid=false;return 0;}++e.cursor;
     if(length==3u&&name[0]=='A'&&name[1]=='B'&&name[2]=='S'){
      if(first==(-2147483647-1)){e.valid=false;return 0;}value=first<0?-first:first;
     }else if(length==3u&&name[0]=='S'&&name[1]=='G'&&name[2]=='N')value=first<0?-1:(first>0?1:0);
     else if(length==3u&&name[0]=='S'&&name[1]=='Q'&&name[2]=='R')value=integer_sqrt(first);
     else if(length==3u&&name[0]=='R'&&name[1]=='N'&&name[2]=='D'){
      if(first<=0){e.valid=false;return 0;}random_state=random_state*1664525u+1013904223u;
      value=(i32)((random_state>>1)%(u32)first);
     }else{e.valid=false;return 0;}
    }
   }
  }else if(length==1u)value=e.variables[(u32)(name[0]-'A')];
  else{e.valid=false;return 0;}
 }else{
  if(*e.cursor<'0'||*e.cursor>'9'){e.valid=false;return 0;}
  const u32 limit=negative?2147483648u:2147483647u;u32 n=0;
  while(*e.cursor>='0'&&*e.cursor<='9'){
   const u32 d=(u32)(*e.cursor-'0');if(n>(limit-d)/10u){e.valid=false;return 0;}
   n=n*10u+d;++e.cursor;
  }
  return negative?(n==2147483648u?(-2147483647-1):-(i32)n):(i32)n;
 }
 if(negative){if(value==(-2147483647-1)){e.valid=false;return 0;}value=-value;}
 return value;
}
i32 parse_expression_power(Expression& e){
 i32 value=parse_expression_atom(e);skip_expression_spaces(e);
 if(e.valid&&*e.cursor=='^'){++e.cursor;const i32 exponent=parse_expression_atom(e);
  if(!e.valid||exponent<0||exponent>31){e.valid=false;return 0;}
  i32 result=1;for(i32 i=0;i<exponent;++i)if(!checked_mul(result,value,&result)){e.valid=false;return 0;}value=result;
 }return value;
}
i32 parse_expression_product(Expression& e){
 i32 value=parse_expression_power(e);
 while(e.valid){skip_expression_spaces(e);const char op=*e.cursor;if(op!='*'&&op!='/'&&op!='%')break;
  ++e.cursor;const i32 rhs=parse_expression_power(e);i32 next=0;if(!e.valid)return 0;
  if(op=='*'){if(!checked_mul(value,rhs,&next))e.valid=false;}
  else if(!rhs||(value==(-2147483647-1)&&rhs==-1))e.valid=false;
  else next=op=='/'?value/rhs:value%rhs;if(!e.valid)return 0;value=next;
 }return value;
}
i32 parse_expression_sum(Expression& e) {
    i32 value = parse_expression_product(e);
    while (e.valid) {
        skip_expression_spaces(e);
        const char op = *e.cursor;
        if (op != '+' && op != '-') break;
        ++e.cursor; const i32 rhs = parse_expression_product(e); i32 next = 0;
        if (!e.valid) return 0;
        if (!(op == '+' ? checked_add(value, rhs, &next) : checked_sub(value, rhs, &next))) { e.valid = false; return 0; }
        value = next;
    }
    return value;
}
bool evaluate(const char** cursor, i32* result) {
    Expression e = {*cursor, variables, true};
    *result = parse_expression_sum(e);
    *cursor = e.cursor;
    return e.valid;
}
u32 find_line(u32 number) {
    for (u32 i = 0; i < BASIC_MAX_LINES; ++i) {
        if (!lines[i].number) break;
        if (lines[i].number == number) return i;
    }
    return BASIC_MAX_LINES;
}
void report_error(u32 line, const char* message) {
    console_write("BASIC error at line "); print_integer((i32)line); console_write(": "); console_write_line(message);
}
bool parse_variable(const char** cursor, char* variable) {
    const char* p = skip_spaces(*cursor);
    const char c = upper(*p);
    if (c < 'A' || c > 'Z') return false;
    *variable = c; *cursor = p + 1; return true;
}
bool read_integer_input(i32* result) {
    char buffer[24]; u32 length = 0; bool negative = false, overflow = false;
    for (;;) {
        const int key = keyboard_get_key();
        if (key == '\n' || key == '\r') { console_put_char('\n'); break; }
        if (key == '\b') { if (length) { --length; console_backspace(); } continue; }
        if (key == '-' && !length) { buffer[length++] = '-'; console_put_char('-'); continue; }
        if (key >= '0' && key <= '9') {
            if (length + 1u < sizeof(buffer)) { buffer[length++] = (char)key; console_put_char((char)key); }
            else overflow = true;
        }
    }
    if (overflow || !length || (length == 1u && buffer[0] == '-')) return false;
    buffer[length] = 0;
    u32 at = buffer[0] == '-' ? 1u : 0u;
    negative = at != 0;
    u32 value = 0;
    for (; at < length; ++at) {
        const u32 d = (u32)(buffer[at] - '0');
        const u32 limit = negative ? 2147483648u : 2147483647u;
        if (value > (limit - d) / 10u) return false;
        value = value * 10u + d;
    }
    *result = negative ? (value == 2147483648u ? (-2147483647 - 1) : -(i32)value) : (i32)value;
    return true;
}
bool parse_target(const char* p, u32* target) {
    p = skip_spaces(p); if (*p < '0' || *p > '9') return false;
    u32 value = 0;
    while (*p >= '0' && *p <= '9') {
        const u32 d = (u32)(*p++ - '0');
        if (value > (0xFFFFFFFFu - d) / 10u) return false;
        value = value * 10u + d;
    }
    if (!value || (*p && !is_space(*p) && *p != ',')) return false;
    *target = value; return true;
}
bool parse_assignment(const char* p,char* variable,i32* value){
 if(!parse_variable(&p,variable))return false;p=skip_spaces(p);bool indexed=false;u32 index=0u;
 if(*p=='('){++p;i32 parsed=0;if(!evaluate(&p,&parsed)||parsed<0)return false;p=skip_spaces(p);
  if(*p++!=')'||(u32)parsed>=BASIC_ARRAY_ITEMS)return false;index=(u32)parsed;indexed=true;
  const u32 slot=(u32)(*variable-'A');if(!array_sizes[slot]||index>=array_sizes[slot])return false;
 }
 p=skip_spaces(p);if(*p++!='=')return false;p=skip_spaces(p);
 if(!evaluate(&p,value)||*skip_spaces(p))return false;
 if(indexed)arrays[(u32)(*variable-'A')][index]=*value;
 else variables[(u32)(*variable-'A')]=*value;
 return true;
}
bool parse_string_atom(const char** cursor,char* output,u32 capacity){
 if(!cursor||!output||capacity<2u)return false;
 const char* p=skip_spaces(*cursor);u32 n=0;output[0]=0;
 if(*p=='"'){
  ++p;
  while(*p){
   if(*p=='"'){
    if(p[1]=='"'){if(n+1u>=capacity)return false;output[n++]='"';p+=2;continue;}
    ++p;output[n]=0;*cursor=p;return true;
   }
   if(n+1u>=capacity)return false;output[n++]=*p++;
  }
  return false;
 }
 char name[8]={0};u32 length=0;
 while(upper(*p)>='A'&&upper(*p)<='Z'){
  if(length+1u>=sizeof(name))return false;name[length++]=upper(*p++);
 }
 if(!length||*p!='$')return false;++p;p=skip_spaces(p);
 if(length==1u){
  const u32 slot=(u32)(name[0]-'A');
  if(*p=='('){
   ++p;i32 index=0;if(!evaluate(&p,&index)||index<0||(u32)index>=string_array_sizes[slot])return false;
   p=skip_spaces(p);if(*p++!=')')return false;
   const char* value=string_arrays[slot][(u32)index];
   while(value[n]&&n+1u<capacity)output[n]=value[n],++n;
   if(value[n])return false;
  }else{
   const char* value=string_variables[slot];
   while(value[n]&&n+1u<capacity)output[n]=value[n],++n;
   if(value[n])return false;
  }
  output[n]=0;*cursor=p;return true;
 }
 if(*p!='(')return false;++p;
 if(length==3u&&name[0]=='C'&&name[1]=='H'&&name[2]=='R'){
  i32 code=0;if(!evaluate(&p,&code)||code<0||code>255)return false;
  p=skip_spaces(p);if(*p++!=')')return false;
  if(code){output[0]=(char)code;output[1]=0;}*cursor=p;return true;
 }
 if(length==3u&&name[0]=='S'&&name[1]=='T'&&name[2]=='R'){
  i32 value=0;if(!evaluate(&p,&value))return false;p=skip_spaces(p);if(*p++!=')')return false;
  char digits[12];u32 count=0;bool neg=value<0;u32 magnitude=neg?(u32)(-(value+1))+1u:(u32)value;
  do{digits[count++]=(char)('0'+magnitude%10u);magnitude/=10u;}while(magnitude&&count<sizeof(digits));
  if(neg)output[n++]='-';while(count&&n+1u<capacity)output[n++]=digits[--count];output[n]=0;*cursor=p;return true;
 }
 if((length==4u&&name[0]=='L'&&name[1]=='E'&&name[2]=='F'&&name[3]=='T') ||
    (length==5u&&name[0]=='R'&&name[1]=='I'&&name[2]=='G'&&name[3]=='H'&&name[4]=='T') ||
    (length==3u&&name[0]=='M'&&name[1]=='I'&&name[2]=='D')){
  char text[BASIC_STRING_BYTES];if(!parse_string_expression(&p,text,sizeof(text)))return false;
  p=skip_spaces(p);if(*p++!=',')return false;
  i32 first=0;if(!evaluate(&p,&first)||first<0)return false;
  i32 amount=-1;if(length==3u){p=skip_spaces(p);if(*p==','){++p;if(!evaluate(&p,&amount)||amount<0)return false;}}
  p=skip_spaces(p);if(*p++!=')')return false;
  u32 text_length=0;while(text[text_length])++text_length;u32 offset=0,count=0;
  if(length==4u&&name[0]=='L')count=(u32)first<text_length?(u32)first:text_length;
  else if(length==5u&&name[0]=='R'){count=(u32)first<text_length?(u32)first:text_length;offset=text_length-count;}
  else if(first>0&&(u32)first<=text_length){offset=(u32)first-1u;count=text_length-offset;if(amount>=0&&(u32)amount<count)count=(u32)amount;}
  if(count>=capacity)count=capacity-1u;for(u32 i=0;i<count;++i)output[i]=text[offset+i];output[count]=0;*cursor=p;return true;
 }
 if(length==5u&&((name[0]=='U'&&name[1]=='C'&&name[2]=='A'&&name[3]=='S'&&name[4]=='E')||
                 (name[0]=='L'&&name[1]=='C'&&name[2]=='A'&&name[3]=='S'&&name[4]=='E'))){
  char text[BASIC_STRING_BYTES];if(!parse_string_expression(&p,text,sizeof(text)))return false;p=skip_spaces(p);if(*p++!=')')return false;
  for(u32 i=0;text[i]&&i+1u<capacity;++i){char c=text[i];if(name[0]=='U'&&c>='a'&&c<='z')c=(char)(c-'a'+'A');if(name[0]=='L'&&c>='A'&&c<='Z')c=(char)(c-'A'+'a');output[i]=c;n=i+1u;}output[n]=0;*cursor=p;return true;
 }
 if(length==5u&&name[0]=='S'&&name[1]=='P'&&name[2]=='A'&&name[3]=='C'&&name[4]=='E'){
  i32 count=0;if(!evaluate(&p,&count)||count<0)return false;p=skip_spaces(p);if(*p++!=')')return false;
  u32 size=(u32)count;if(size>=capacity)size=capacity-1u;for(u32 i=0;i<size;++i)output[i]=' ';output[size]=0;*cursor=p;return true;
 }
 if(length==6u&&name[0]=='S'&&name[1]=='T'&&name[2]=='R'&&name[3]=='I'&&name[4]=='N'&&name[5]=='G'){
  i32 count=0;if(!evaluate(&p,&count)||count<0)return false;p=skip_spaces(p);if(*p++!=',')return false;i32 code=0;
  if(*skip_spaces(p)=='"'||(upper(*skip_spaces(p))>='A'&&upper(*skip_spaces(p))<='Z'&&skip_spaces(p)[1]=='$')){
   char one[BASIC_STRING_BYTES];if(!parse_string_expression(&p,one,sizeof(one))||one[0]==0||one[1]!=0)return false;code=(unsigned char)one[0];
  }else if(!evaluate(&p,&code)||code<0||code>255)return false;
  p=skip_spaces(p);if(*p++!=')')return false;u32 size=(u32)count;if(size>=capacity)size=capacity-1u;for(u32 i=0;i<size;++i)output[i]=(char)code;output[size]=0;*cursor=p;return true;
 }
 return false;
}
bool parse_string_expression(const char** cursor,char* output,u32 capacity){
 if(!parse_string_atom(cursor,output,capacity))return false;
 const char* p=*cursor;
 for(;;){
  p=skip_spaces(p);if(*p!='+')break;++p;char right[BASIC_STRING_BYTES];
  if(!parse_string_atom(&p,right,sizeof(right)))return false;
  u32 left_length=0,right_length=0;while(output[left_length])++left_length;while(right[right_length])++right_length;
  if(left_length+right_length>=capacity)return false;
  for(u32 i=0;i<right_length;++i)output[left_length+i]=right[i];
  output[left_length+right_length]=0;
 }
 *cursor=p;return true;
}
bool string_function_start(const char* p,const char* name){
 while(*name){if(upper(*p++)!=*name++)return false;}
 return *p=='$';
}
bool string_expression_start(const char* p){
 p=skip_spaces(p);
 if(*p=='"'||(upper(*p)>='A'&&upper(*p)<='Z'&&p[1]=='$'))return true;
 return string_function_start(p,"CHR")||string_function_start(p,"STR")||
        string_function_start(p,"LEFT")||string_function_start(p,"RIGHT")||
        string_function_start(p,"MID")||string_function_start(p,"UCASE")||
        string_function_start(p,"LCASE")||string_function_start(p,"SPACE")||
        string_function_start(p,"STRING");
}
bool parse_condition_factor(const char** cursor,bool* result){
 const char* p=skip_spaces(*cursor);bool negate=false;
 while(word_equal(p,"NOT")){negate=!negate;p=after_word(p);}
 char op[3]={0,0,0};bool condition=false;
 const bool string_mode=string_expression_start(p);
 if(string_mode){
  char left[BASIC_STRING_BYTES],right[BASIC_STRING_BYTES];
  if(!parse_string_expression(&p,left,sizeof(left)))return false;
  p=skip_spaces(p);if(*p=='='||*p=='<'||*p=='>'||*p=='!'){op[0]=*p++;if(*p=='='||(op[0]=='<'&&*p=='>'))op[1]=*p++;}
  else return false;if(op[0]=='!'&&!op[1])return false;
  if(!parse_string_expression(&p,right,sizeof(right)))return false;
  u32 i=0;while(left[i]&&right[i]&&left[i]==right[i])++i;
  const int cmp=(unsigned char)left[i]<(unsigned char)right[i]?-1:((unsigned char)left[i]>(unsigned char)right[i]?1:0);
  condition=op[0]=='='?cmp==0:op[0]=='!'?cmp!=0:op[0]=='<'?(op[1]=='='?cmp<=0:op[1]=='>'?cmp!=0:cmp<0):(op[1]=='='?cmp>=0:cmp>0);
 }else{
  i32 left=0,right=0;if(!evaluate(&p,&left))return false;p=skip_spaces(p);
  if(*p=='='||*p=='<'||*p=='>'||*p=='!'){op[0]=*p++;if(*p=='='||(op[0]=='<'&&*p=='>'))op[1]=*p++;}
  else return false;if(op[0]=='!'&&!op[1])return false;
  if(!evaluate(&p,&right))return false;
  condition=op[0]=='='?left==right:op[0]=='!'?left!=right:op[0]=='<'?(op[1]=='='?left<=right:op[1]=='>'?left!=right:left<right):(op[1]=='='?left>=right:left>right);
 }
 *cursor=p;*result=negate?!condition:condition;return true;
}
bool parse_condition_and(const char** cursor,bool* result){
 const char* p=*cursor;bool value=false;if(!parse_condition_factor(&p,&value))return false;
 while(word_equal(p,"AND")){p=after_word(p);bool right=false;if(!parse_condition_factor(&p,&right))return false;value=value&&right;}
 *cursor=p;*result=value;return true;
}
bool parse_condition(const char** cursor,bool* result){
 const char* p=*cursor;bool value=false;if(!parse_condition_and(&p,&value))return false;
 while(word_equal(p,"OR")){p=after_word(p);bool right=false;if(!parse_condition_and(&p,&right))return false;value=value||right;}
 *cursor=p;*result=value;return true;
}
bool parse_string_assignment(const char* p){
 char variable=0;if(!parse_variable(&p,&variable)||*p++!='$')return false;
 p=skip_spaces(p);bool indexed=false;u32 index=0;const u32 slot=(u32)(variable-'A');
 if(*p=='('){
  ++p;i32 parsed=0;if(!evaluate(&p,&parsed)||parsed<0||(u32)parsed>=string_array_sizes[slot])return false;
  p=skip_spaces(p);if(*p++!=')')return false;indexed=true;index=(u32)parsed;
 }
 p=skip_spaces(p);if(*p++!='=')return false;
 char value[BASIC_STRING_BYTES];if(!parse_string_expression(&p,value,sizeof(value))||*skip_spaces(p))return false;
 char* destination=indexed?string_arrays[slot][index]:string_variables[slot];
 for(u32 i=0;i<BASIC_STRING_BYTES;++i)destination[i]=value[i];return true;
}
bool print_statement(const char* p){
 bool newline=true;
 for(;;){
  p=skip_spaces(p);if(!*p)break;
  if(*p=='"'||(upper(*p)>='A'&&upper(*p)<='Z'&&p[1]=='$')){
   char value[BASIC_STRING_BYTES];if(!parse_string_expression(&p,value,sizeof(value)))return false;
   console_write(value);
  }else{i32 value=0;if(!evaluate(&p,&value))return false;print_integer(value);}
  p=skip_spaces(p);if(*p==';'||*p==','){newline=false;++p;continue;}
  if(*p)return false;newline=true;break;
 }
 if(newline)console_put_char('\n');return true;
}
bool read_string_input(char* output,u32 capacity){
 if(!output||capacity<2u)return false;u32 n=0;bool overflow=false;
 for(;;){const int key=keyboard_get_key();if(key=='\n'||key=='\r'){console_put_char('\n');break;}
  if(key=='\b'||key==127){if(n){--n;console_backspace();}continue;}
  if(key>=32&&key<127){if(n+1u<capacity){output[n++]=(char)key;console_put_char((char)key);}else overflow=true;}
 }output[n]=0;return !overflow;
}
bool input_statement(const char* p){
 p=skip_spaces(p);
 if(*p=='"'){++p;while(*p&&*p!='"')console_put_char(*p++);if(*p!='"')return false;++p;p=skip_spaces(p);if(*p==';'||*p==',')++p;}else console_write("? ");
 char variable=0;if(!parse_variable(&p,&variable))return false;
 const u32 slot=(u32)(variable-'A');
 if(*p=='$'){
  ++p;p=skip_spaces(p);bool indexed=false;u32 index=0;
  if(*p=='('){++p;i32 parsed=0;if(!evaluate(&p,&parsed)||parsed<0||(u32)parsed>=string_array_sizes[slot])return false;
   p=skip_spaces(p);if(*p++!=')')return false;indexed=true;index=(u32)parsed;}
  if(*skip_spaces(p))return false;
  return read_string_input(indexed?string_arrays[slot][index]:string_variables[slot],BASIC_STRING_BYTES);
 }
 if(*skip_spaces(p))return false;i32 value=0;if(!read_integer_input(&value))return false;
 variables[slot]=value;return true;
}
bool validate_control_flow(u32 line_count) {
    BasicBlock stack[BASIC_MAX_BLOCK_DEPTH];
    u32 depth = 0u;
    for (u32 i = 0; i < line_count; ++i) {
        const char* statement = skip_spaces(lines[i].text);
        if (word_equal(statement, "FOR")) {
            const char* p = after_word(statement);
            char variable = 0;
            if (!parse_variable(&p, &variable)) continue;
            if (depth >= BASIC_MAX_BLOCK_DEPTH) {
                report_error(lines[i].number, "structured loop nesting exceeds 32 levels.");
                return false;
            }
            stack[depth++] = {i, 'F', variable};
        } else if (word_equal(statement, "WHILE")) {
            if (depth >= BASIC_MAX_BLOCK_DEPTH) {
                report_error(lines[i].number, "structured loop nesting exceeds 32 levels.");
                return false;
            }
            stack[depth++] = {i, 'W', 0};
        } else if (word_equal(statement, "NEXT")) {
            if (!depth || stack[depth - 1u].kind != 'F') {
                report_error(lines[i].number, "NEXT has no matching FOR at this nesting level.");
                return false;
            }
            const char* p = after_word(statement);
            if (*p) {
                const char variable = upper(*p++);
                if (variable != stack[depth - 1u].variable || *skip_spaces(p)) {
                    report_error(lines[i].number, "NEXT variable does not match its FOR statement.");
                    return false;
                }
            }
            --depth;
        } else if (word_equal(statement, "WEND")) {
            if (!depth || stack[depth - 1u].kind != 'W') {
                report_error(lines[i].number, "WEND has no matching WHILE at this nesting level.");
                return false;
            }
            if (*after_word(statement)) {
                report_error(lines[i].number, "WEND does not accept an argument.");
                return false;
            }
            --depth;
        }
    }
    if (depth) {
        const BasicBlock& open = stack[depth - 1u];
        report_error(lines[open.line_index].number,
            open.kind == 'F' ? "FOR has no matching NEXT." : "WHILE has no matching WEND.");
        return false;
    }
    return true;
}

bool load_program(const char* filename, u32* count) {
    u32 length = 0;
    if (!filesystem_ready()) { console_write_line("BASIC: mount a FAT32 volume first."); return false; }
    if (!filename || !*filename) { console_write_line("Usage: basic FILE.BAS"); return false; }
    if (!filesystem_read_file(filename, source, BASIC_MAX_SOURCE, &length) || length >= BASIC_MAX_SOURCE) {
        console_write_line("BASIC: file not found, read error, or source exceeds 32 KiB."); return false;
    }
    source[length] = 0;
    for (u32 i = 0; i < BASIC_MAX_LINES; ++i) lines[i] = {};
    *count = 0;
    u32 pos = 0;
    while (pos < length) {
        char raw[BASIC_LINE_BYTES]; u32 n = 0;
        while (pos < length && source[pos] != '\n') {
            if (n + 1u >= sizeof(raw)) { console_write_line("BASIC: source line exceeds 159 characters."); return false; }
            raw[n++] = source[pos++];
        }
        if (pos < length && source[pos] == '\n') ++pos;
        if (n && raw[n - 1u] == '\r') --n;
        raw[n] = 0;
        const char* p = skip_spaces(raw);
        if (!*p) continue;
        u32 number = 0; bool has_number = false;
        while (*p >= '0' && *p <= '9') {
            has_number = true; const u32 d = (u32)(*p++ - '0');
            if (number > (99999u - d) / 10u) { console_write_line("BASIC: invalid line number."); return false; }
            number = number * 10u + d;
        }
        if (!has_number || !number || *skip_spaces(p) == 0) {
            console_write_line("BASIC: every statement needs a line number and command."); return false;
        }
        if (*count >= BASIC_MAX_LINES) { console_write_line("BASIC: maximum 256 source lines reached."); return false; }
        BasicLine item = {}; item.number = number;
        p = skip_spaces(p);
        u32 j = 0; while (p[j] && j + 1u < sizeof(item.text)) { item.text[j] = p[j]; ++j; }
        item.text[j] = 0;
        u32 insert = *count;
        while (insert && lines[insert - 1u].number > item.number) { lines[insert] = lines[insert - 1u]; --insert; }
        if ((insert && lines[insert - 1u].number == item.number) ||
            (insert < *count && lines[insert].number == item.number)) {
            console_write_line("BASIC: duplicate line number."); return false;
        }
        lines[insert] = item; ++*count;
    }
    data_count=0u;data_index=0u;
    for(u32 i=0;i<*count;++i){
        if(!word_equal(lines[i].text,"DATA"))continue;
        const char* p=after_word(lines[i].text);
        while(*p){
            p=skip_spaces(p);if(!*p)break;
            if(data_count>=BASIC_MAX_DATA){console_write_line("BASIC: DATA table limit is 256 values.");return false;}
            BasicData item={};item.line_number=lines[i].number;
            if(*p=='"'){
                ++p;u32 n=0;bool closed=false;
                while(*p){
                    if(*p=='"'){
                        if(p[1]=='"'){if(n+1u>=sizeof(item.text))return false;item.text[n++]='"';p+=2;continue;}
                        ++p;closed=true;break;
                    }
                    if(n+1u>=sizeof(item.text))return false;item.text[n++]=*p++;
                }
                if(!closed)return false;item.text[n]=0;item.is_string=true;
            }else{
                bool negative=false;if(*p=='+'||*p=='-'){negative=*p=='-';++p;}
                if(*p<'0'||*p>'9')return false;
                u32 n=0,limit=negative?2147483648u:2147483647u;
                while(*p>='0'&&*p<='9'){u32 d=(u32)(*p++-'0');if(n>(limit-d)/10u)return false;n=n*10u+d;}
                item.number=negative?(n==2147483648u?(-2147483647-1):-(i32)n):(i32)n;
            }
            data_items[data_count++]=item;p=skip_spaces(p);
            if(!*p)break;if(*p++!=',')return false;
        }
    }
    if (!*count) { console_write_line("BASIC: source file contains no numbered statements."); return false; }
    return validate_control_flow(*count);
}
}

void basic_run(const char* filename) {
    u32 line_count = 0;
    if (!load_program(filename, &line_count)) return;
    for(u32 i=0;i<26u;++i){
        variables[i]=0;array_sizes[i]=0u;string_array_sizes[i]=0u;string_variables[i][0]=0;user_functions[i]={};
        for(u32 j=0;j<BASIC_ARRAY_ITEMS;++j)arrays[i][j]=0;
        for(u32 j=0;j<BASIC_STRING_ARRAY_ITEMS;++j)string_arrays[i][j][0]=0;
    }
    for_depth=gosub_depth=while_depth=function_depth=0u;random_state=0x4B495842u;data_index=0u;
    console_write("KIX BASIC running "); console_write_line(filename);
    u32 pc = 0, steps = 0;
    while (pc < line_count && steps++ < BASIC_MAX_STEPS) {
        const u32 current_line = lines[pc].number;
        const char* statement = skip_spaces(lines[pc].text);
        u32 target = 0;
        if (word_equal(statement, "REM")) { ++pc; continue; }
        if (word_equal(statement, "PRINT")) {
            if (!print_statement(after_word(statement))) { report_error(current_line, "invalid PRINT expression."); return; }
        } else if (word_equal(statement, "INPUT")) {
            if (!input_statement(after_word(statement))) { report_error(current_line, "INPUT failed: invalid value, type mismatch, or input exceeds the variable limit."); return; }
        } else if (word_equal(statement, "CLS")) {
            console_clear();
        } else if (word_equal(statement,"DATA")) {
            // DATA constants are collected when the source file is loaded.
        } else if (word_equal(statement,"READ")) {
            const char* p=after_word(statement);
            for(;;){
                char variable=0;if(!parse_variable(&p,&variable)||data_index>=data_count){report_error(current_line,"READ has no matching DATA value.");return;}
                const u32 slot=(u32)(variable-'A');p=skip_spaces(p);bool string_type=false,indexed=false;u32 index=0;
                if(*p=='$'){string_type=true;++p;}
                p=skip_spaces(p);
                if(*p=='('){
                    ++p;i32 parsed=0;if(!evaluate(&p,&parsed)||parsed<0){report_error(current_line,"invalid READ array index.");return;}
                    p=skip_spaces(p);if(*p++!=')'){report_error(current_line,"invalid READ array syntax.");return;}
                    indexed=true;index=(u32)parsed;
                    if(string_type){if(index>=string_array_sizes[slot]){report_error(current_line,"READ string array is not dimensioned.");return;}}
                    else if(!array_sizes[slot]||index>=array_sizes[slot]){report_error(current_line,"READ numeric array is not dimensioned.");return;}
                }
                const BasicData& item=data_items[data_index++];
                if(string_type!=item.is_string){report_error(current_line,"READ variable type does not match DATA.");return;}
                if(string_type){
                    char* out=indexed?string_arrays[slot][index]:string_variables[slot];
                    for(u32 j=0;j<BASIC_STRING_BYTES;++j)out[j]=item.text[j];
                }else if(indexed)arrays[slot][index]=item.number;else variables[slot]=item.number;
                p=skip_spaces(p);if(!*p)break;if(*p++!=','){report_error(current_line,"READ expects comma-separated variables.");return;}
            }
        } else if (word_equal(statement,"RESTORE")) {
            const char* p=after_word(statement);
            if(!*p)data_index=0u;
            else{u32 line=0;if(!parse_target(p,&line)){report_error(current_line,"RESTORE expects a line number.");return;}
                data_index=0u;while(data_index<data_count&&data_items[data_index].line_number<line)++data_index;}
        } else if (word_equal(statement,"RANDOMIZE")) {
            const char* p=after_word(statement);i32 seed=0;
            if(!evaluate(&p,&seed)||*skip_spaces(p)){report_error(current_line,"RANDOMIZE expects an integer expression.");return;}
            random_state=(u32)seed^0x4B495842u;
        } else if (word_equal(statement,"ON")) {
            const char* p=after_word(statement);i32 choice=0;
            if(!evaluate(&p,&choice)){report_error(current_line,"ON expects a selector expression.");return;}
            p=skip_spaces(p);bool gosub=false;
            if(word_equal(p,"GOTO"))p=after_word(p);
            else if(word_equal(p,"GOSUB")){gosub=true;p=after_word(p);}
            else{report_error(current_line,"ON requires GOTO or GOSUB.");return;}
            u32 selected=0,index=0;
            for(;;){
                u32 destination=0;if(!parse_target(p,&destination)){report_error(current_line,"ON target list is invalid.");return;}
                ++index;if(choice>0&&index==(u32)choice)selected=destination;
                while(*p>='0'&&*p<='9')++p;p=skip_spaces(p);
                if(!*p)break;if(*p++!=','){report_error(current_line,"ON targets must be comma separated.");return;}p=skip_spaces(p);
            }
            if(selected){
                target=find_line(selected);if(target>=line_count){report_error(current_line,"ON target does not exist.");return;}
                if(gosub){if(gosub_depth>=16u){report_error(current_line,"GOSUB stack overflow.");return;}gosub_stack[gosub_depth++]=pc+1u;}
                pc=target;continue;
            }
        } else if (word_equal(statement,"DEF")) {
            const char* p=after_word(statement);char name[4]={0};u32 n=0;
            while(upper(*p)>='A'&&upper(*p)<='Z'&&n<3u)name[n++]=upper(*p++);
            if(n!=3u||name[0]!='F'||name[1]!='N'||name[2]<'A'||name[2]>'Z'){report_error(current_line,"DEF syntax: DEF FNA(X)=expression.");return;}
            p=skip_spaces(p);if(*p++!='('){report_error(current_line,"DEF requires a parameter in parentheses.");return;}
            char parameter=0;if(!parse_variable(&p,&parameter)){report_error(current_line,"DEF parameter must be A..Z.");return;}
            p=skip_spaces(p);if(*p++!=')'){report_error(current_line,"DEF parameter list is invalid.");return;}
            p=skip_spaces(p);if(*p++!='='){report_error(current_line,"DEF requires '=' before the expression.");return;}
            p=skip_spaces(p);u32 length=0;while(p[length]&&length+1u<BASIC_FN_BODY)++length;
            if(!length||p[length]){report_error(current_line,"DEF function body is empty or too long.");return;}
            BasicFunction& fn=user_functions[(u32)(name[2]-'A')];fn.defined=true;fn.parameter=parameter;
            for(u32 j=0;j<=length;++j)fn.body[j]=p[j];
        } else if (word_equal(statement,"SAVE") || word_equal(statement,"LOAD") ||
                   word_equal(statement,"SAVE$") || word_equal(statement,"LOAD$")) {
            const bool loading=word_equal(statement,"LOAD")||word_equal(statement,"LOAD$");
            const bool string_mode=word_equal(statement,"SAVE$")||word_equal(statement,"LOAD$");
            const char* p=after_word(statement);char filename[13]={0};u32 fn=0;
            if(*p++!='"'){report_error(current_line,"file statement expects a quoted 8.3 filename.");return;}
            while(*p&&*p!='"'&&fn<12u)filename[fn++]=*p++;
            if(*p++!='"'||!fn||fn>12u){report_error(current_line,"invalid BASIC data filename.");return;}
            p=skip_spaces(p);if(*p++!=','){report_error(current_line,"file statement expects a variable after the filename.");return;}
            p=skip_spaces(p);char variable=0;if(!parse_variable(&p,&variable)){report_error(current_line,"file statement expects a variable.");return;}
            const u32 slot=(u32)(variable-'A');p=skip_spaces(p);bool indexed=false;u32 index=0;
            if(string_mode){
                if(*p++!='$'){report_error(current_line,"SAVE$/LOAD$ requires a string variable.");return;}
                if(*p=='('){++p;i32 parsed=0;if(!evaluate(&p,&parsed)||parsed<0||(u32)parsed>=string_array_sizes[slot]){report_error(current_line,"invalid string array index.");return;}
                    p=skip_spaces(p);if(*p++!=')'){report_error(current_line,"invalid string array syntax.");return;}indexed=true;index=(u32)parsed;}
            }else if(*p=='('){
                ++p;i32 parsed=0;if(!evaluate(&p,&parsed)||parsed<0||!array_sizes[slot]||(u32)parsed>=array_sizes[slot]){report_error(current_line,"invalid numeric array index.");return;}
                p=skip_spaces(p);if(*p++!=')'){report_error(current_line,"invalid numeric array syntax.");return;}indexed=true;index=(u32)parsed;
            }
            if(*skip_spaces(p)){report_error(current_line,"unexpected text after file statement.");return;}
            if(string_mode){
                char* value=indexed?string_arrays[slot][index]:string_variables[slot];
                if(loading){
                    char buffer[BASIC_STRING_BYTES]={0};u32 length=0;
                    if(!filesystem_read_file(filename,buffer,sizeof(buffer)-1u,&length)||length>=sizeof(buffer)){report_error(current_line,"LOAD$ could not read the file or file is too large.");return;}
                    buffer[length]=0;for(u32 j=0;j<sizeof(buffer);++j)value[j]=buffer[j];
                }else{
                    u32 length=0;while(value[length])++length;
                    if(!filesystem_write_file(filename,value,length)){report_error(current_line,"SAVE$ could not write the file.");return;}
                }
            }else{
                i32 number=indexed?arrays[slot][index]:variables[slot];
                if(loading){
                    char buffer[24]={0};u32 length=0;
                    if(!filesystem_read_file(filename,buffer,sizeof(buffer)-1u,&length)){report_error(current_line,"LOAD could not read the file.");return;}
                    buffer[length]=0;const char* q=buffer;bool neg=false;if(*q=='+'||*q=='-'){neg=*q=='-';++q;}
                    if(*q<'0'||*q>'9'){report_error(current_line,"LOAD file does not contain an integer.");return;}
                    u32 parsed=0,limit=neg?2147483648u:2147483647u;
                    while(*q>='0'&&*q<='9'){u32 d=(u32)(*q++-'0');if(parsed>(limit-d)/10u){report_error(current_line,"LOAD integer is out of range.");return;}parsed=parsed*10u+d;}
                    if(*skip_spaces(q)){report_error(current_line,"LOAD file contains extra data.");return;}
                    number=neg?(parsed==2147483648u?(-2147483647-1):-(i32)parsed):(i32)parsed;
                    if(indexed)arrays[slot][index]=number;else variables[slot]=number;
                }else{
                    char buffer[16];u32 count=0;bool neg=number<0;u32 magnitude=neg?(u32)(-(number+1))+1u:(u32)number;
                    char digits[12];u32 dn=0;do{digits[dn++]=(char)('0'+magnitude%10u);magnitude/=10u;}while(magnitude&&dn<sizeof(digits));
                    if(neg)buffer[count++]='-';while(dn)buffer[count++]=digits[--dn];
                    if(!filesystem_write_file(filename,buffer,count)){report_error(current_line,"SAVE could not write the file.");return;}
                }
            }
        } else if (word_equal(statement, "END") || word_equal(statement, "STOP")) {
            break;
        } else if (word_equal(statement, "GOTO")) {
            if (!parse_target(after_word(statement), &target) || (pc = find_line(target)) >= line_count) {
                report_error(current_line, "GOTO target does not exist."); return;
            }
            continue;
        } else if (word_equal(statement, "GOSUB")) {
            if (!parse_target(after_word(statement), &target) || (target = find_line(target)) >= line_count || gosub_depth >= 16u) {
                report_error(current_line, "invalid GOSUB target or stack overflow."); return;
            }
            gosub_stack[gosub_depth++] = pc + 1u; pc = target; continue;
        } else if (word_equal(statement, "RETURN")) {
            if (!gosub_depth) { report_error(current_line, "RETURN without GOSUB."); return; }
            pc = gosub_stack[--gosub_depth]; continue;
        } else if (word_equal(statement, "IF")) {
            const char* p=after_word(statement);bool condition=false;
            if(!parse_condition(&p,&condition)){report_error(current_line,"invalid IF condition; use comparisons with AND, OR or NOT.");return;}
            p=skip_spaces(p);if(!word_equal(p,"THEN")){report_error(current_line,"IF requires THEN line-number.");return;}
            p=after_word(p);if(!parse_target(p,&target)){report_error(current_line,"IF THEN target is invalid.");return;}
            while(*p>='0'&&*p<='9')++p;p=skip_spaces(p);u32 alternate=0;bool has_else=false;
            if(word_equal(p,"ELSE")){p=after_word(p);if(!parse_target(p,&alternate)){report_error(current_line,"IF ELSE target is invalid.");return;}
                has_else=true;while(*p>='0'&&*p<='9')++p;p=skip_spaces(p);}
            if(*p){report_error(current_line,"unexpected text after IF branch.");return;}
            if(condition){pc=find_line(target);if(pc>=line_count){report_error(current_line,"THEN target does not exist.");return;}continue;}
            if(has_else){pc=find_line(alternate);if(pc>=line_count){report_error(current_line,"ELSE target does not exist.");return;}continue;}
        } else if (word_equal(statement, "DIM")) {
            const char* p=after_word(statement);char variable=0;
            if(!parse_variable(&p,&variable)){report_error(current_line,"DIM syntax: DIM A(size) or DIM A$(size).");return;}
            p=skip_spaces(p);bool string_type=false;if(*p=='$'){string_type=true;++p;}
            p=skip_spaces(p);if(*p++!='('){report_error(current_line,"DIM requires an array size.");return;}
            i32 size=0;const i32 maximum=string_type?(i32)BASIC_STRING_ARRAY_ITEMS:(i32)BASIC_ARRAY_ITEMS;
            if(!evaluate(&p,&size)||size<1||size>maximum){report_error(current_line,"array size is outside the supported range.");return;}
            p=skip_spaces(p);if(*p++!=')'||*skip_spaces(p)){report_error(current_line,"invalid DIM syntax.");return;}
            const u32 slot=(u32)(variable-'A');
            if(string_type){string_array_sizes[slot]=(u32)size;for(u32 j=0;j<BASIC_STRING_ARRAY_ITEMS;++j)string_arrays[slot][j][0]=0;}
            else{array_sizes[slot]=(u32)size;for(u32 j=0;j<BASIC_ARRAY_ITEMS;++j)arrays[slot][j]=0;}
        } else if (word_equal(statement, "WHILE")) {
            const char* p=after_word(statement);bool condition=false;
            if(!parse_condition(&p,&condition)||*skip_spaces(p)){report_error(current_line,"invalid WHILE condition; use comparisons with AND, OR or NOT.");return;}
            if(!condition){
                if(while_depth&&while_stack[while_depth-1u]==pc)--while_depth;
                u32 depth=1u;++pc;while(pc<line_count&&depth){
                    if(word_equal(lines[pc].text,"WHILE"))++depth;
                    else if(word_equal(lines[pc].text,"WEND"))--depth;
                    ++pc;
                }
                if(depth){report_error(current_line,"WHILE has no matching WEND.");return;}
                continue;
            }
            if(!while_depth||while_stack[while_depth-1u]!=pc){
                if(while_depth>=16u){report_error(current_line,"WHILE stack overflow.");return;}
                while_stack[while_depth++]=pc;
            }
        } else if (word_equal(statement, "WEND")) {
            if(!while_depth){report_error(current_line,"WEND without WHILE.");return;}
            pc=while_stack[while_depth-1u];continue;
        } else if (word_equal(statement, "FOR")) {
            const char* p = after_word(statement); char variable = 0; i32 start = 0, limit = 0, step = 1;
            if (!parse_variable(&p, &variable) || *skip_spaces(p) != '=') { report_error(current_line, "FOR syntax: FOR I=1 TO 10 [STEP 1]."); return; }
            p = skip_spaces(p); ++p;
            if (!evaluate(&p, &start)) { report_error(current_line, "invalid FOR start value."); return; }
            p = skip_spaces(p); if (!word_equal(p, "TO")) { report_error(current_line, "FOR requires TO."); return; }
            p = after_word(p); if (!evaluate(&p, &limit)) { report_error(current_line, "invalid FOR limit."); return; }
            p = skip_spaces(p);
            if (*p) {
                if (!word_equal(p, "STEP")) { report_error(current_line, "invalid FOR option."); return; }
                p = after_word(p); if (!evaluate(&p, &step) || !step) { report_error(current_line, "STEP must be a non-zero integer."); return; }
            }
            variables[variable - 'A'] = start;
            if ((step > 0 && start > limit) || (step < 0 && start < limit)) {
                u32 depth = 1u; ++pc;
                while (pc < line_count && depth) {
                    if (word_equal(lines[pc].text, "FOR")) ++depth;
                    else if (word_equal(lines[pc].text, "NEXT")) --depth;
                    ++pc;
                }
                continue;
            }
            if (for_depth >= 16u) { report_error(current_line, "FOR stack overflow."); return; }
            for_stack[for_depth++] = {pc + 1u, variable, limit, step};
        } else if (word_equal(statement, "LET")) {
            const char* p=after_word(statement);
            if(!parse_string_assignment(p)){
                char variable=0;i32 value=0;
                if(!parse_assignment(p,&variable,&value)){
                    report_error(current_line,"LET syntax: LET A = expression or LET A$ = string.");return;
                }
            }
        } else if (word_equal(statement, "NEXT")) {
            if (!for_depth) { report_error(current_line, "NEXT without FOR."); return; }
            const char* p = after_word(statement); const char variable = upper(*p);
            ForFrame& frame = for_stack[for_depth - 1u];
            if (variable && variable != frame.variable) { report_error(current_line, "NEXT variable does not match FOR."); return; }
            i32 next = 0;
            if (!checked_add(variables[frame.variable - 'A'], frame.step, &next)) { report_error(current_line, "FOR counter overflow."); return; }
            variables[frame.variable - 'A'] = next;
            if ((frame.step > 0 && next <= frame.limit) || (frame.step < 0 && next >= frame.limit)) pc = frame.line_index;
            else { --for_depth; ++pc; }
            continue;
        } else {
            const char* p=statement;char variable=0;i32 value=0;
            if(!parse_string_assignment(p)&&!parse_assignment(p,&variable,&value)){
                report_error(current_line,"unknown command or invalid assignment.");return;
            }
        }
        ++pc;
    }
    if (steps >= BASIC_MAX_STEPS) console_write_line("BASIC: execution limit reached (possible infinite loop).");
    else console_write_line("KIX BASIC finished.");
}
