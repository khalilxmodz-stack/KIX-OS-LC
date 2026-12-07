#include "kix_program.h"
void _start(const KixProgramAPI* api) {
    static const unsigned char payload[]="KIX-FILEOPS-ATOMIC-COPY-MOVE";
    unsigned char buffer[64];unsigned int length=0;
    if(!api||!api->file_write||!api->file_read||!api->file_copy||!api->file_remove){if(api&&api->puts)api->puts("KIXFILEOPS_FAIL: API unavailable\n");return;}
    (void)api->file_remove("SRCOPY.TXT");(void)api->file_remove("COPIED.TXT");(void)api->file_remove("MOVED.TXT");
    if(api->file_write("SRCOPY.TXT",payload,sizeof(payload))!=0||
       api->file_copy("SRCOPY.TXT","COPIED.TXT",0)!=0||
       api->file_copy("COPIED.TXT","MOVED.TXT",1)!=0){
        api->puts("KIXFILEOPS_FAIL: copy/move rejected\n");
        (void)api->file_remove("SRCOPY.TXT");(void)api->file_remove("COPIED.TXT");(void)api->file_remove("MOVED.TXT");return;
    }
    if(api->file_read("MOVED.TXT",buffer,sizeof(buffer),&length)!=0||length!=sizeof(payload)){
        api->puts("KIXFILEOPS_FAIL: moved data missing\n");
    }else{unsigned int i=0;for(;i<length&&buffer[i]==payload[i];++i){}if(i==length)api->puts("KIXFILEOPS_PASS\n");else api->puts("KIXFILEOPS_FAIL: content mismatch\n");}
    if(api->file_read("COPIED.TXT",buffer,sizeof(buffer),&length)==0)api->puts("KIXFILEOPS_FAIL: source retained after move\n");
    (void)api->file_remove("SRCOPY.TXT");(void)api->file_remove("COPIED.TXT");(void)api->file_remove("MOVED.TXT");
}
