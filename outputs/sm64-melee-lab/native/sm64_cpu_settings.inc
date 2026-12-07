#ifndef SMB_CPU_SETTINGS_INC
#define SMB_CPU_SETTINGS_INC
/* Menu overrides are separate from the legacy warm-up roster count. */
static int smb_cpu_value(const char* key,int fallback,int low,int high) {
    const char* text=getenv(key);char* end=NULL;
    long value=text?strtol(text,&end,10):fallback;
    if(text&&(!*text||!end||*end))value=fallback;
    return value<low?low:value>high?high:(int)value;
}
static unsigned smb_cpu_limit_count(unsigned count) {
    unsigned limit=(unsigned)smb_cpu_value("SMB_CPU_LIMIT",3,0,3);
    return count<limit?count:limit;
}
static unsigned smb_cpu_level(unsigned authored) {
    return (unsigned)smb_cpu_value("SMB_CPU_LEVEL",(int)authored,1,9);
}
static unsigned smb_cpu_encounter_count(unsigned authored) {
    return (unsigned)smb_cpu_value("SMB_CPU_LIMIT",(int)authored,0,3);
}
static int smb_cpu_settings_path(char* path,size_t size) {
    const char* options=getenv("SMB_OPTIONS_PATH");
    if(!options||!*options)return 0;
    int n=snprintf(path,size,"%s.cpu",options);return n>0&&(size_t)n<size;
}
static void smb_cpu_settings_load(int* count,int* level) {
    *count=0;*level=3;char path[4096];
    FILE* f=smb_cpu_settings_path(path,sizeof path)?fopen(path,"r"):NULL;
    if(f){int c,l;if(fscanf(f,"SMCPU1 %d %d",&c,&l)==2&&c>=0&&c<=3&&l>=1&&l<=9){*count=c;*level=l;}fclose(f);}
    *count=smb_cpu_value("SMB_CPU_LIMIT",*count,0,3);
    *level=smb_cpu_value("SMB_CPU_LEVEL",*level,1,9);
}
static void smb_cpu_settings_apply(int count,int level,int save) {
    char number[16];snprintf(number,sizeof number,"%d",count);setenv("SMB_CPU_LIMIT",number,1);
    snprintf(number,sizeof number,"%d",level);setenv("SMB_CPU_LEVEL",number,1);
    if(save&&!getenv("SMB_CPU_SETTINGS_NO_SAVE")){
        char path[4096];FILE* f=smb_cpu_settings_path(path,sizeof path)?fopen(path,"w"):NULL;
        if(f){fprintf(f,"SMCPU1 %d %d\n",count,level);fclose(f);}
    }
}
#endif
