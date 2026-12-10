#include "basic.hpp"
#include "console.hpp"
#include "filesystem.hpp"
#include "keyboard.hpp"
#include "types.hpp"

namespace {
const u32 BASIC_MAX_SOURCE=32768u,BASIC_MAX_LINES=256u,BASIC_LINE_BYTES=160u,BASIC_MAX_STEPS=500000u;
const u32 BASIC_ARRAY_ITEMS=64u,BASIC_STRING_BYTES=64u;
struct BasicLine{u32 number;char text[BASIC_LINE_BYTES];};
struct Expression{const char* cursor;const i32* variables;bool valid;};
struct ForFrame{u32 line_index;char variable;i32 limit;i32 step;};
BasicLine lines[BASIC_MAX_LINES];char source[BASIC_MAX_SOURCE+1u];i32 variables[26];
i32 arrays[26][BASIC_ARRAY_ITEMS];u32 array_sizes[26];char string_variables[26][BASIC_STRING_BYTES];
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
i32 integer_sqrt(i32 value){
 if(value<0)return 0;u32 n=(u32)value,root=0u,bit=1u<<30;
 while(bit>n)bit>>=2;while(bit){if(n>=root+bit){n-=root+bit;root=(root>>1)+bit;}else root>>=1;bit>>=2;}return(i32)root;
}
i32 parse_expression_atom(Expression& e){
 skip_expression_spaces(e);bool negative=false;
 if(*e.cursor=='+'||*e.cursor=='-'){negative=*e.cursor=='-';++e.cursor;skip_expression_spaces(e);}
 i32 value=0;
 if(*e.cursor=='('){++e.cursor;value=parse_expression_sum(e);skip_expression_spaces(e);if(*e.cursor!=')')e.valid=false;else ++e.cursor;}
 else if(upper(*e.cursor)>='A'&&upper(*e.cursor)<='Z'){
  char name[8]={0};u32 length=0;
  while(upper(*e.cursor)>='A'&&upper(*e.cursor)<='Z'){if(length+1u>=sizeof(name)){e.valid=false;return 0;}name[length++]=upper(*e.cursor++);}
  skip_expression_spaces(e);
  if(*e.cursor=='('){
   ++e.cursor;const i32 first=parse_expression_sum(e);if(!e.valid)return 0;skip_expression_spaces(e);
   if(length==1u){
    if(*e.cursor!=')'){e.valid=false;return 0;}++e.cursor;
    const u32 slot=(u32)(name[0]-'A'),index=first<0?BASIC_ARRAY_ITEMS:(u32)first;
    if(!array_sizes[slot]||index>=array_sizes[slot]){e.valid=false;return 0;}value=arrays[slot][index];
   }else if(length==3u&&((name[0]=='M'&&name[1]=='I'&&name[2]=='N')||(name[0]=='M'&&name[1]=='A'&&name[2]=='X'))){
    if(*e.cursor!=','){e.valid=false;return 0;}++e.cursor;const i32 second=parse_expression_sum(e);skip_expression_spaces(e);
    if(!e.valid||*e.cursor!=')'){e.valid=false;return 0;}++e.cursor;
    value=name[1]=='I'?(first<second?first:second):(first>second?first:second);
   }else{
    if(*e.cursor!=')'){e.valid=false;return 0;}++e.cursor;
    if(length==3u&&name[0]=='A'&&name[1]=='B'&&name[2]=='S'){if(first==(-2147483647-1)){e.valid=false;return 0;}value=first<0?-first:first;}
    else if(length==3u&&name[0]=='S'&&name[1]=='G'&&name[2]=='N')value=first<0?-1:(first>0?1:0);
    else if(length==3u&&name[0]=='S'&&name[1]=='Q'&&name[2]=='R')value=integer_sqrt(first);
    else if(length==3u&&name[0]=='R'&&name[1]=='N'&&name[2]=='D'){if(first<=0){e.valid=false;return 0;}random_state=random_state*1664525u+1013904223u;value=(i32)((random_state>>1)%(u32)first);}
    else{e.valid=false;return 0;}
   }
  }else if(length==1u)value=e.variables[(u32)(name[0]-'A')];
  else{e.valid=false;return 0;}
 }else{
  if(*e.cursor<'0'||*e.cursor>'9'){e.valid=false;return 0;}
  const u32 limit=negative?2147483648u:2147483647u;u32 n=0;
  while(*e.cursor>='0'&&*e.cursor<='9'){const u32 d=(u32)(*e.cursor-'0');if(n>(limit-d)/10u){e.valid=false;return 0;}n=n*10u+d;++e.cursor;}
  return negative?(n==2147483648u?(-2147483647-1):-(i32)n):(i32)n;
 }
 if(negative){if(value==(-2147483647-1)){e.valid=false;return 0;}value=-value;}return value;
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
    char buffer[24]; u32 length = 0; bool negative = false;
    for (;;) {
        const int key = keyboard_get_key();
        if (key == '\n' || key == '\r') {
            console_put_char('\n'); break;
        }
        if (key == '\b') {
            if (length) { --length; console_backspace(); }
            continue;
        }
        if (key == '-' && !length) { buffer[length++] = '-'; console_put_char('-'); continue; }
        if (key >= '0' && key <= '9' && length + 1u < sizeof(buffer)) {
            buffer[length++] = (char)key; console_put_char((char)key);
        }
    }
    if (!length || (length == 1u && buffer[0] == '-')) return false;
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
bool parse_string_assignment(const char* p){
 char variable=0;if(!parse_variable(&p,&variable)||*p++!='$')return false;
 p=skip_spaces(p);if(*p++!='=')return false;p=skip_spaces(p);if(*p++!='"')return false;
 char value[BASIC_STRING_BYTES];u32 n=0;while(*p&&*p!='"'){if(n+1u>=sizeof(value))return false;value[n++]=*p++;}
 if(*p++!='"'||*skip_spaces(p))return false;value[n]=0;
 for(u32 i=0;i<sizeof(value);++i)string_variables[(u32)(variable-'A')][i]=value[i];return true;
}
bool print_statement(const char* p){
 bool newline=true;
 for(;;){p=skip_spaces(p);if(!*p)break;
  if(*p=='"'){++p;while(*p&&*p!='"')console_put_char(*p++);if(*p!='"')return false;++p;}
  else if(upper(*p)>='A'&&upper(*p)<='Z'&&p[1]=='$'){const u32 index=(u32)(upper(*p)-'A');p+=2;console_write(string_variables[index]);}
  else{i32 value=0;if(!evaluate(&p,&value))return false;print_integer(value);}
  p=skip_spaces(p);if(*p==';'||*p==','){newline=false;++p;continue;}if(*p)return false;newline=true;break;
 }
 if(newline)console_put_char('\n');return true;
}
bool read_string_input(char* output,u32 capacity){
 if(!output||capacity<2u)return false;u32 n=0;
 for(;;){const int key=keyboard_get_key();if(key=='\n'||key=='\r'){console_put_char('\n');break;}
  if(key=='\b'||key==127){if(n){--n;console_backspace();}continue;}
  if(key>=32&&key<127&&n+1u<capacity){output[n++]=(char)key;console_put_char((char)key);}
 }output[n]=0;return true;
}
bool input_statement(const char* p){
 p=skip_spaces(p);
 if(*p=='"'){++p;while(*p&&*p!='"')console_put_char(*p++);if(*p!='"')return false;++p;p=skip_spaces(p);if(*p==';'||*p==',')++p;}else console_write("? ");
 char variable=0;if(!parse_variable(&p,&variable))return false;
 if(*p=='$'){++p;if(*skip_spaces(p))return false;return read_string_input(string_variables[(u32)(variable-'A')],BASIC_STRING_BYTES);}
 if(*skip_spaces(p))return false;i32 value=0;if(!read_integer_input(&value))return false;
 variables[(u32)(variable-'A')]=value;return true;
}
bool load_program(const char* filename, u32* count) {
    u32 length = 0;
    if (!filesystem_ready()) { console_write_line("BASIC: mount a FAT32 volume first."); return false; }
    if (!filename || !*filename) { console_write_line("Usage: basic FILE.BAS"); return false; }
    if (!filesystem_read_file(filename, source, BASIC_MAX_SOURCE, &length) || length >= BASIC_MAX_SOURCE) {
        console_write_line("BASIC: file not found, read error, or source exceeds 16 KiB."); return false;
    }
    source[length] = 0;
    for (u32 i = 0; i < BASIC_MAX_LINES; ++i) lines[i] = {};
    *count = 0;
    u32 pos = 0;
    while (pos < length) {
        char raw[BASIC_LINE_BYTES]; u32 n = 0;
        while (pos < length && source[pos] != '\n') {
            if (n + 1u >= sizeof(raw)) { console_write_line("BASIC: source line exceeds 111 characters."); return false; }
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
        if (*count >= BASIC_MAX_LINES) { console_write_line("BASIC: maximum 128 source lines reached."); return false; }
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
    return *count != 0;
}
}

void basic_run(const char* filename) {
    u32 line_count = 0;
    if (!load_program(filename, &line_count)) return;
    for(u32 i=0;i<26u;++i){variables[i]=0;array_sizes[i]=0u;string_variables[i][0]=0;
        for(u32 j=0;j<BASIC_ARRAY_ITEMS;++j)arrays[i][j]=0;}
    for_depth=gosub_depth=while_depth=0u;random_state=0x4B495842u;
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
            if (!input_statement(after_word(statement))) { report_error(current_line, "INPUT expects a variable and a numeric value."); return; }
        } else if (word_equal(statement, "CLS")) {
            console_clear();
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
            const char* p = after_word(statement); i32 left = 0, right = 0;
            if (!evaluate(&p, &left)) { report_error(current_line, "invalid IF expression."); return; }
            p = skip_spaces(p); char comparison[3] = {0,0,0};
            if (*p == '=' || *p == '<' || *p == '>' || *p == '!') {
                comparison[0] = *p++;
                if (*p == '=' || (comparison[0] == '<' && *p == '>')) comparison[1] = *p++;
            } else { report_error(current_line, "IF requires =, <>, !=, <, <=, > or >=."); return; }
            if (!evaluate(&p, &right)) { report_error(current_line, "invalid IF right-hand expression."); return; }
            p = skip_spaces(p); if (!word_equal(p, "THEN")) { report_error(current_line, "IF requires THEN line-number."); return; }
            if (*comparison == '=' ? left == right :
                comparison[0] == '!' ? left != right :
                comparison[0] == '<' ? (comparison[1] == '=' ? left <= right : comparison[1] == '>' ? left != right : left < right) :
                (comparison[1] == '=' ? left >= right : left > right)) {
                if (!parse_target(after_word(p), &target) || (pc = find_line(target)) >= line_count) {
                    report_error(current_line, "THEN target does not exist."); return;
                }
                continue;
            }
        } else if (word_equal(statement, "DIM")) {
            const char* p=after_word(statement);char variable=0;
            if(!parse_variable(&p,&variable)){report_error(current_line,"DIM syntax: DIM A(size).");return;}
            p=skip_spaces(p);if(*p++!='('){report_error(current_line,"DIM requires an array size.");return;}
            i32 size=0;if(!evaluate(&p,&size)||size<1||size>(i32)BASIC_ARRAY_ITEMS){report_error(current_line,"array size must be 1..64.");return;}
            p=skip_spaces(p);if(*p++!=')'||*skip_spaces(p)){report_error(current_line,"invalid DIM syntax.");return;}
            const u32 slot=(u32)(variable-'A');array_sizes[slot]=(u32)size;
            for(u32 j=0;j<BASIC_ARRAY_ITEMS;++j)arrays[slot][j]=0;
        } else if (word_equal(statement, "WHILE")) {
            const char* p=after_word(statement);i32 left=0,right=0;
            if(!evaluate(&p,&left)){report_error(current_line,"invalid WHILE expression.");return;}
            p=skip_spaces(p);char op[3]={0,0,0};
            if(*p=='='||*p=='<'||*p=='>'||*p=='!'){op[0]=*p++;if(*p=='='||(op[0]=='<'&&*p=='>'))op[1]=*p++;}
            else{report_error(current_line,"WHILE needs a comparison operator.");return;}
            if(!evaluate(&p,&right)||*skip_spaces(p)){report_error(current_line,"invalid WHILE comparison.");return;}
            const bool condition=op[0]=='='?left==right:op[0]=='!'?left!=right:
                op[0]=='<'?(op[1]=='='?left<=right:op[1]=='>'?left!=right:left<right):
                (op[1]=='='?left>=right:left>right);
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
