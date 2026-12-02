/* Native brightness mailbox -> real AUO AUX backlight, never software dimming.
 * Writes are locked to display0x200, DPCD0x723, one byte, level13..255 plus verified zero while display idle.
 * Existing GPU binaries, modes, backlight mode and power state are untouched. */
#pragma push_macro("main")
#undef main
#define main aux_read_probe_main
#include "aux-read.c"
#undef main
#pragma pop_macro("main")
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdlib.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include <poll.h>
#include <spawn.h>
#include <sys/wait.h>
#include <IOKit/graphics/IOGraphicsLib.h>
#include "display-policy.h"
extern char **environ;
static int offArmed;
static pid_t guardianParent;
static int actual_display_power(void) {
    io_service_t w=unique("IODisplayWrangler");if(!w)return -1;
    CFTypeRef p=IORegistryEntryCreateCFProperty(w,CFSTR("IOPowerManagement"),NULL,0);
    IOObjectRelease(w);int state=-1,max=-1;
    if(p && CFGetTypeID(p)==CFDictionaryGetTypeID()){
        CFTypeRef a=CFDictionaryGetValue(p,CFSTR("CurrentPowerState")),b=CFDictionaryGetValue(p,CFSTR("MaxPowerState"));
        if(a && CFGetTypeID(a)==CFNumberGetTypeID())CFNumberGetValue(a,kCFNumberIntType,&state);
        if(b && CFGetTypeID(b)==CFNumberGetTypeID())CFNumberGetValue(b,kCFNumberIntType,&max);
    }
    if(p)CFRelease(p);return max==4?state:-1;
}
static int (*power_reader)(void)=actual_display_power;
static int boot_flags_safe(void) {
    io_registry_entry_t chosen=IORegistryEntryFromPath(kIOMainPortDefault,"IODeviceTree:/chosen");
    if(!chosen)return 0;
    CFTypeRef v=IORegistryEntryCreateCFProperty(chosen,CFSTR("boot-args"),NULL,0);IOObjectRelease(chosen);
    char text[2048]={0};int readable=0;
    if(v && CFGetTypeID(v)==CFDataGetTypeID() && CFDataGetLength(v)<(CFIndex)sizeof(text)){
        memcpy(text,CFDataGetBytePtr(v),(size_t)CFDataGetLength(v));readable=1;
    }else if(v && CFGetTypeID(v)==CFStringGetTypeID())readable=CFStringGetCString(v,text,sizeof(text),kCFStringEncodingUTF8);
    if(v)CFRelease(v);if(!readable)return 0;
    int dpms=0,copy=0,fb=0,accel=0;char *save=NULL;
    for(char *token=strtok_r(text," \t\n",&save);token;token=strtok_r(NULL," \t\n",&save)){
        if(!strcmp(token,"-nvrmnodpms"))dpms=1;
        if(!strcmp(token,"-nvrmnoflip"))copy=1;
        if(!strcmp(token,"nvfb=1"))fb=1;
        if(!strcmp(token,"nvaccel=1"))accel=1;
        if(!strncmp(token,"nvrmacpibl=",11) || !strcmp(token,"-x") || !strcmp(token,"-nvoff"))return 0;
    }
    return dpms && copy && fb && accel;
}

static uint32_t targetObject;
static io_service_t mailbox;
static volatile sig_atomic_t stopped;
static int armed;
static void stop_signal(int value){stopped=value;}

static io_service_t panel_service(void) {
    io_iterator_t it=0;io_service_t found=0,entry;
    if(IOServiceGetMatchingServices(kIOMainPortDefault,IOServiceMatching("IODisplay"),&it))return 0;
    while((entry=IOIteratorNext(it))){
        if(number(entry,"DisplayVendorID")==0x6af && number(entry,"DisplayProductID")==0x8ea6){
            if(found){IOObjectRelease(found);found=0;IOObjectRelease(entry);break;}
            found=entry;
        }else IOObjectRelease(entry);
    }
    IOObjectRelease(it);return found;
}
static int sleep_protected(void) {
    io_service_t pm=unique("IOPMrootDomain");
    if(!pm)return 0;
    CFTypeRef v=IORegistryEntryCreateCFProperty(pm,CFSTR("SleepDisabled"),NULL,0);
    int yes=v && CFGetTypeID(v)==CFBooleanGetTypeID() && CFBooleanGetValue(v);
    if(v)CFRelease(v);IOObjectRelease(pm);return yes;
}
static int mode_matches(void) {
    io_service_t fb=unique("NVRMNVDAFramebuffer");if(!fb)return 0;
    int yes=number(fb,"IOFBCurrentPixelClock")==1206000000 && number(fb,"IOFBCurrentPixelCountReal")==10048000;
    IOObjectRelease(fb);return yes;
}
static int read_byte(uint32_t address,uint8_t *value) {
    Aux a={.display=0x200,.cmd=9,.address=address,.size=0,.reply=UINT32_MAX};
    memset(a.data,0xa5,sizeof(a.data));
    /* Same whitelist as the separately tested read-only probe. */
    if(!((address>=0x700 && address<=0x703)||(address>=0x720 && address<=0x727)))return 1;
    Control p={.client=root,.object=targetObject,.cmd=0x731341,.params=(uint64_t)(uintptr_t)&a,.size=sizeof(a),.status=UINT32_MAX};
    kern_return_t kr=esc(0x2a,&p,sizeof(p));
    if(kr || p.status || a.reply || a.size!=1){printf("READ failure address=0x%x IOKit=0x%x RM=0x%x reply=%u count=%u\n",address,kr,p.status,a.reply,a.size);return 1;}
    *value=a.data[0];return 0;
}
static int full_state(uint8_t *level) {
    const uint32_t addresses[]={0x700,0x701,0x702,0x703,0x720,0x721,0x722,0x723,0x724,0x725,0x726,0x727};
    const uint8_t expected[]={4,0x8b,0x86,0x0d,0,0x0a,0,0,8,8,8,0};
    uint8_t bytes[2][12];
    for(unsigned p=0;p<2;p++)for(unsigned i=0;i<12;i++)if(read_byte(addresses[i],&bytes[p][i]))return 1;
    if(memcmp(bytes[0],bytes[1],12)){puts("STATE gate: the two single-byte rounds differ; no write.");return 1;}
    for(unsigned i=0;i<12;i++)if(i!=7 && bytes[0][i]!=expected[i]){printf("STATE gate: address=0x%x actual=0x%02x expected=0x%02x; no write.\n",addresses[i],bytes[0][i],expected[i]);return 1;}
    if(bytes[0][7]!=0 && bytes[0][7]<13){printf("STATE gate: brightness=%u below allowed minimum13; no write.\n",bytes[0][7]);return 1;}
    *level=bytes[0][7];return 0;
}
static int quick_state(void) {
    const uint32_t addresses[]={0x721,0x722,0x724,0x725,0x726};
    const uint8_t expected[]={0x0a,0,8,8,8};uint8_t value;
    if(!mode_matches() || !sleep_protected())return 1;
    for(unsigned i=0;i<5;i++)if(read_byte(addresses[i],&value) || value!=expected[i])return 1;
    return 0;
}
static int write_allowed(const Aux *a,size_t bytes) {
    if(!armed || !conn || !root || !targetObject || bytes!=sizeof(Aux))return 0;
    if(a->subdevice || a->display!=0x200 || a->addressOnly || a->cmd!=8 || a->address!=0x723 || a->size)return 0;
    if(a->data[0]<13 && !(a->data[0]==0 && offArmed && power_reader()>=1 && power_reader()<=2))return 0;
    for(unsigned i=1;i<16;i++)if(a->data[i])return 0;
    return 1;
}
static int write_request(Aux *a,size_t bytes) {
    if(!write_allowed(a,bytes))return 2;
    Control p={.client=root,.object=targetObject,.cmd=0x731341,.params=(uint64_t)(uintptr_t)a,.size=sizeof(*a),.status=UINT32_MAX};
    kern_return_t kr=esc(0x2a,&p,sizeof(p));
    if(kr || p.status || a->reply || a->size!=1){printf("WRITE failure IOKit=0x%x RM=0x%x reply=%u count=%u\n",kr,p.status,a->reply,a->size);return 1;}
    return 0;
}
static int write_level(uint8_t level) {
    Aux a={.display=0x200,.cmd=8,.address=0x723,.size=0,.reply=UINT32_MAX};a.data[0]=level;
    int result=write_request(&a,sizeof(a));if(result)return result;
    uint8_t actual=0,msb=1,mode=0;
    if(read_byte(0x723,&actual) || read_byte(0x722,&msb) || read_byte(0x721,&mode) || actual!=level || msb || mode!=0x0a)return 1;
    return 0;
}
static uint8_t level_for_percent(unsigned p) {
    if(p<5)p=5;if(p>100)p=100;
    return (uint8_t)((p*255+50)/100);
}
static int status(int ready,unsigned percent,unsigned error) {
    if(!mailbox)return 1;
    const void *keys[]={CFSTR("ControllerReady"),CFSTR("AppliedPercent"),CFSTR("ControllerError")};
    int p=(int)percent,e=(int)error;
    CFNumberRef pn=CFNumberCreate(NULL,kCFNumberIntType,&p),en=CFNumberCreate(NULL,kCFNumberIntType,&e);
    if(!pn || !en){if(pn)CFRelease(pn);if(en)CFRelease(en);return 1;}
    const void *values[]={ready?kCFBooleanTrue:kCFBooleanFalse,pn,en};
    CFDictionaryRef dict=CFDictionaryCreate(NULL,keys,values,3,&kCFTypeDictionaryKeyCallBacks,&kCFTypeDictionaryValueCallBacks);
    kern_return_t kr=dict?IORegistryEntrySetCFProperties(mailbox,dict):kIOReturnNoMemory;
    if(dict)CFRelease(dict);CFRelease(pn);CFRelease(en);
    if(kr)printf("Mailbox status rejected: 0x%x\n",kr);
    return kr!=0;
}
static int prepare_target(void) {
    if(!boot_flags_safe()){puts("BOOT gate: known copy/DPMS isolation flags absent or firmware probe present; no hardware access.");return 1;}
    io_service_t panel=panel_service(),fb=unique("NVRMNVDAFramebuffer"),rm=unique("NVRM");
    int result=1;uint8_t expectedEdid[128];
    if(!panel || !fb || !rm || !sleep_protected()){printf("REGISTRY gate: panel=%u framebuffer=%u rm=%u sleepProtected=%d; no hardware access.\n",panel,fb,rm,sleep_protected());goto done;}
    CFTypeRef data=IORegistryEntryCreateCFProperty(panel,CFSTR("IODisplayEDID"),NULL,0);
    int have=data && CFGetTypeID(data)==CFDataGetTypeID() && CFDataGetLength(data)>=128;
    if(have)memcpy(expectedEdid,CFDataGetBytePtr(data),128);
    if(data)CFRelease(data);
    io_registry_entry_t pci=0;IORegistryEntryGetParentEntry(rm,kIOServicePlane,&pci);
    int match=have && number(fb,"IOFBCurrentPixelClock")==1206000000 && number(fb,"IOFBCurrentPixelCountReal")==10048000 &&
        pci && number(pci,"vendor-id")==0x10de && number(pci,"device-id")==0x2757;
    if(!match)printf("REGISTRY gate: EDID=%d clock=%llu pixelCount=%llu vendor=0x%llx device=0x%llx; no hardware access.\n",have,(unsigned long long)number(fb,"IOFBCurrentPixelClock"),(unsigned long long)number(fb,"IOFBCurrentPixelCountReal"),(unsigned long long)number(pci,"vendor-id"),(unsigned long long)number(pci,"device-id"));
    if(pci)IOObjectRelease(pci);if(!match)goto done;
    if(mailbox){
        io_registry_entry_t parent=0;uint64_t rmId=0,parentId=1;
        IORegistryEntryGetRegistryEntryID(rm,&rmId);
        if(!IORegistryEntryGetParentEntry(mailbox,kIOServicePlane,&parent)){IORegistryEntryGetRegistryEntryID(parent,&parentId);IOObjectRelease(parent);}
        if(rmId!=parentId || number(mailbox,"BladeAUXProtocol")!=1){printf("REGISTRY gate: RM=0x%llx mailboxParent=0x%llx protocol=%llu; no hardware access.\n",(unsigned long long)rmId,(unsigned long long)parentId,(unsigned long long)number(mailbox,"BladeAUXProtocol"));goto done;}
    }
    kern_return_t kr=IOServiceOpen(rm,mach_task_self(),0,&conn);
    if(kr){printf("NVRM IOServiceOpen=0x%x\n",kr);goto done;}
    root=allocate(0,0x41,NULL,0);if(!root)goto done;
    uint32_t devices=0;
    if(control(root,0x204,&devices,sizeof(devices)) || !devices || (devices&(devices-1)))goto done;
    Device d={.device=(uint32_t)__builtin_ctz(devices),.vaMode=2};
    uint32_t device=allocate(root,0x80,&d,sizeof(d));targetObject=device?allocate(device,0x73,NULL,0):0;
    if(!targetObject)goto done;
    Heads h={0};uint32_t active=0;
    if(control(targetObject,0x730102,&h,sizeof(h)) || !h.count || h.count>8)goto done;
    for(unsigned i=0;i<h.count;i++){Active a={.head=i};if(control(targetObject,0x73010c,&a,sizeof(a)))goto done;active|=a.display;}
    if(active!=0x200)goto done;
    Internal internal={0};
    if(control(targetObject,0x730116,&internal,sizeof(internal)) || !(internal.internal&0x200) || !(internal.available&0x200))goto done;
    Edid e={.display=0x200,.flags=1};
    if(control(targetObject,0x730245,&e,sizeof(e)) || e.size<128 || e.size>2048 || memcmp(e.data,expectedEdid,128))goto done;
    result=0;
done:
    if(panel)IOObjectRelease(panel);if(fb)IOObjectRelease(fb);if(rm)IOObjectRelease(rm);
    return result;
}
static int restore(void) {
    uint8_t current=0;
    if(!read_byte(0x723,&current) && current==255)return 0;
    if(!armed)return 1;
    return write_level(255);
}
static int linear_percent(unsigned *percent) {
    io_service_t p=panel_service();if(!p)return 1;
    CFTypeRef all=IORegistryEntryCreateCFProperty(p,CFSTR("IODisplayParameters"),NULL,0);IOObjectRelease(p);
    int value=-1,min=-1,max=-1;
    if(all && CFGetTypeID(all)==CFDictionaryGetTypeID()){
        CFTypeRef linear=CFDictionaryGetValue(all,CFSTR("linear-brightness"));
        if(linear && CFGetTypeID(linear)==CFDictionaryGetTypeID()){
            const char *names[]={"value","min","max"};int *out[]={&value,&min,&max};
            for(unsigned i=0;i<3;i++){
                CFStringRef k=CFStringCreateWithCString(NULL,names[i],kCFStringEncodingUTF8);
                CFTypeRef n=CFDictionaryGetValue(linear,k);CFRelease(k);
                if(n && CFGetTypeID(n)==CFNumberGetTypeID())CFNumberGetValue(n,kCFNumberIntType,out[i]);
            }
        }
    }
    if(all)CFRelease(all);
    if(min!=0 || max!=100 || value<0 || value>100)return 1;
    *percent=(unsigned)(value<5?5:value);return 0;
}
static int queue_native_percent(unsigned percent) {
    if(percent<5 || percent>100 || power_reader()!=4)return 1;
    io_service_t p=panel_service();if(!p)return 1;
    IOReturn r=IODisplaySetIntegerParameter(p,0,CFSTR("linear-brightness"),(int)percent);
    IOObjectRelease(p);return r!=kIOReturnSuccess;
}
static int byte_wait(int fd,int timeout,char *value) {
    struct pollfd p={.fd=fd,.events=POLLIN};int n;
    do{n=poll(&p,1,timeout);}while(n<0 && errno==EINTR && !stopped);
    return n>0 && read(fd,value,1)==1?0:1;
}
static int high_pipe(int out[2]) {
    int raw[2];if(pipe(raw))return 1;
    out[0]=fcntl(raw[0],F_DUPFD_CLOEXEC,10);out[1]=fcntl(raw[1],F_DUPFD_CLOEXEC,10);
    close(raw[0]);close(raw[1]);if(out[0]>=0 && out[1]>=0)return 0;
    if(out[0]>=0)close(out[0]);if(out[1]>=0)close(out[1]);return 1;
}
static int start_guard(const char *path,int lock,int *ready,int *heartbeat,pid_t *pid) {
    /* The launchd process normally opens its lock as fd3. Preserve a high
     * source before assigning the child's ready/heartbeat/lock to fd3/4/5. */
    int inherited=fcntl(lock,F_DUPFD_CLOEXEC,10);
    if(inherited<0){printf("GUARD spawn: duplicate lock failed: %s\n",strerror(errno));return 1;}
    int r[2],c[2];if(high_pipe(r)){close(inherited);puts("GUARD spawn: ready pipe failed.");return 1;}
    if(high_pipe(c)){close(inherited);close(r[0]);close(r[1]);puts("GUARD spawn: heartbeat pipe failed.");return 1;}
    posix_spawn_file_actions_t acts;int error=posix_spawn_file_actions_init(&acts);
    if(error){close(inherited);close(r[0]);close(r[1]);close(c[0]);close(c[1]);printf("GUARD spawn: file actions failed: %s\n",strerror(error));return 1;}
    if(!error)error=posix_spawn_file_actions_adddup2(&acts,r[1],3);
    if(!error)error=posix_spawn_file_actions_adddup2(&acts,c[0],4);
    if(!error)error=posix_spawn_file_actions_adddup2(&acts,inherited,5);
    for(unsigned i=0;i<2;i++){
        if(!error)error=posix_spawn_file_actions_addclose(&acts,r[i]);
        if(!error)error=posix_spawn_file_actions_addclose(&acts,c[i]);
    }
    if(!error)error=posix_spawn_file_actions_addclose(&acts,inherited);
    if(!error && lock>=6)error=posix_spawn_file_actions_addclose(&acts,lock);
    char *args[]={(char *)path,"--guard",NULL};
    posix_spawnattr_t attr;int initialized=posix_spawnattr_init(&attr)==0;
    if(!initialized && !error)error=EINVAL;
    if(!error)error=posix_spawnattr_setflags(&attr,POSIX_SPAWN_SETPGROUP);
    if(!error)error=posix_spawnattr_setpgroup(&attr,0);
    if(!error)error=posix_spawn(pid,path,&acts,&attr,args,environ);
    if(initialized)posix_spawnattr_destroy(&attr);
    posix_spawn_file_actions_destroy(&acts);close(inherited);close(r[1]);close(c[0]);
    if(error){close(r[0]);close(c[1]);printf("GUARD spawn failed: %s (%d)\n",strerror(error),error);return 1;}
    *ready=r[0];*heartbeat=c[1];return 0;
}
static int guard_loop(void) {
    char message=0;
    if(write(3,"R",1)!=1 || byte_wait(4,15000,&message) || message!='A'){cleanup();return 21;}
    armed=1;
    if(write(3,"A",1)!=1){int r=restore();cleanup();return r?22:0;}
    close(3);
    for(;;){
        if(!byte_wait(4,8000,&message)){
            if(message=='H')continue;
            if(message=='C'){cleanup();return 0;}
        }
        puts("GUARD: controller heartbeat lost; restore nonzero backlight and stop parent.");
        if(guardianParent>1 && getppid()==guardianParent)kill(guardianParent,SIGTERM);
        int r=restore();if(mailbox)status(0,100,3);
        printf("GUARD: emergency255 restore=%s\n",r?"UNCONFIRMED":"YES");cleanup();return r?22:0;
    }
}
static int inherited_lock_valid(void) {
    struct stat st,path;
    return !fstat(5,&st) && S_ISREG(st.st_mode) && st.st_uid==0 && st.st_nlink==1 && !(st.st_mode&077) &&
        !lstat("/private/tmp/blade16-native-backlight-controller.lock",&path) &&
        S_ISREG(path.st_mode) && path.st_dev==st.st_dev && path.st_ino==st.st_ino;
}
static int finish_guard(pid_t pid,int fd,int restored) {
    if(restored && write(fd,"C",1)!=1)puts("GUARD: cancel was not delivered; emergency restore may repeat.");
    close(fd);int code=0;
    for(unsigned i=0;i<100;i++){
        pid_t r=waitpid(pid,&code,WNOHANG);
        if(r==pid){
            if(WIFEXITED(code) && WEXITSTATUS(code)==0)return 0;
            printf("GUARD: PID=%d exited status=%d signal=%d\n",pid,WIFEXITED(code)?WEXITSTATUS(code):-1,WIFSIGNALED(code)?WTERMSIG(code):0);return 1;
        }
        if(r<0)break;
        struct timespec delay={.tv_nsec=100000000};nanosleep(&delay,NULL);
    }
    printf("GUARD: PID=%d still owns recovery lock; not confirmed finished.\n",pid);return 1;
}
int main(int argc,char **argv) {
    if(argc==2 && !strcmp(argv[1],"--registry-check")){
        unsigned p=0;int flags=boot_flags_safe(),mode=mode_matches(),sleep=sleep_protected(),power=power_reader(),linearOk=linear_percent(&p)==0;
        printf("Registry: bootIsolation=%d mode120=%d sleepProtected=%d displayPower=%d nativeLinear=%u valid=%d; no hardware opened.\n",flags,mode,sleep,power,p,linearOk);
        return flags && mode && sleep && power==4 && linearOk?0:1;
    }
    int preflight=argc==2 && !strcmp(argv[1],"--preflight");
    int restoreOnly=argc==2 && !strcmp(argv[1],"--restore");
    int guardian=argc==2 && !strcmp(argv[1],"--guard");
    if(argc!=2 || (!preflight && !restoreOnly && !guardian && strcmp(argv[1],"--serve")) || geteuid()!=0)return 2;
    setvbuf(stdout,NULL,_IOLBF,0);signal(SIGPIPE,SIG_IGN);
    struct sigaction action={0};action.sa_handler=stop_signal;sigemptyset(&action.sa_mask);
    sigaction(SIGTERM,&action,NULL);sigaction(SIGINT,&action,NULL);sigaction(SIGHUP,&action,NULL);
    if(guardian){
        if(!inherited_lock_valid()){puts("GUARD startup: inherited fd5 is not the expected safe lock.");return 20;}
        guardianParent=getppid();mailbox=unique("BladeAUXMailbox");uint8_t baseline=0;
        if(!mailbox || prepare_target() || full_state(&baseline) || baseline!=255){printf("GUARD startup: mailbox/target/baseline check failed, baseline=%u.\n",baseline);cleanup();return 20;}
        return guard_loop();
    }
    int lock=-1;
    if(!preflight){
        lock=open("/private/tmp/blade16-native-backlight-controller.lock",O_CREAT|O_RDWR|O_NOFOLLOW|O_CLOEXEC,0600);
        struct stat st;
        if(lock<0 || fstat(lock,&st) || !S_ISREG(st.st_mode) || st.st_uid!=0 || st.st_nlink!=1 || (st.st_mode&077) || flock(lock,LOCK_EX|LOCK_NB)){
            if(lock>=0)close(lock);puts("Controller/guard already running or unsafe lock; no hardware access.");return 8;
        }
    }
    if(!preflight && !restoreOnly){
        unsigned stable=0;
        for(unsigned i=0;i<120 && !stopped;i++){
            mailbox=unique("BladeAUXMailbox");io_service_t panel=mailbox?panel_service():0;
            int ready=panel && mode_matches() && sleep_protected() && power_reader()==4;
            if(panel)IOObjectRelease(panel);stable=ready?stable+1:0;
            if(stable>=3)break;
            if(i%10==0)printf("STARTUP waiting: elapsed=%u stable=%u/3; no hardware access.\n",i,stable);
            if(mailbox){IOObjectRelease(mailbox);mailbox=0;}
            struct timespec delay={.tv_sec=1};nanosleep(&delay,NULL);
        }
        if(!mailbox || stable<3 || stopped){puts("Stable 120Hz/awake/protected registry absent; no AUX write.");return 3;}
    }
    uint8_t current=0;
    if(prepare_target() || full_state(&current)){
        if(mailbox)status(0,100,1);cleanup();if(mailbox)IOObjectRelease(mailbox);return 4;
    }
    if(preflight){
        int ok=current==255 && power_reader()==4;
        puts(ok?"Display controller preflight PASS: known panel/AUX255, 120Hz, awake state4, system sleep protected.":"Preflight failed: expected255 and awake state4; no write.");cleanup();return ok?0:5;
    }
    if(restoreOnly){armed=1;int r=restore();cleanup();return r?9:0;}
    unsigned initial=(unsigned)number(mailbox,"RequestedPercent"),linear=0;
    if(initial<5 || initial>100 || linear_percent(&linear)){printf("STARTUP: native brightness check failed: requested=%u.\n",initial);status(0,100,1);cleanup();return 5;}
    if(current!=255){
        // A cold/warm boot can retain a previous level, including zero. Only
        // recover toward the already verified nonzero baseline before arming.
        armed=1;int recovered=restore()==0;armed=0;
        if(!recovered){status(0,100,1);cleanup();return 5;}
        current=255;puts("STARTUP: retained backlight restored to verified255 before guardian handshake.");
    }
    pid_t pid=0;int ready=-1,heartbeat=-1;
    if(start_guard(argv[0],lock,&ready,&heartbeat,&pid)){status(0,100,3);cleanup();return 6;}
    char message=0;
    int failed=byte_wait(ready,15000,&message) || message!='R';
    if(!failed)failed=write(heartbeat,"A",1)!=1 || byte_wait(ready,1000,&message) || message!='A';
    close(ready);
    if(failed){printf("GUARD startup: handshake failed, last reply=0x%02x.\n",(unsigned char)message);status(0,100,3);finish_guard(pid,heartbeat,0);cleanup();return 6;}
    armed=1;unsigned applied=100;
    if(status(1,applied,0)){int restored=restore()==0;finish_guard(pid,heartbeat,restored);cleanup();return 6;}
    // A retained sleep/dim request can be5 even though the user's linear
    // parameter is81. Rejoin the existing native parameter before following
    // its mailbox, rather than importing that stale power transition.
    if(initial!=linear && queue_native_percent(linear)){
        status(0,100,2);int restored=restore()==0;finish_guard(pid,heartbeat,restored);cleanup();return 6;
    }
    DisplayPolicy policy={.previousPower=4,.resumePercent=linear,.lastLinear=linear,.wakeTicks=20};
    puts("Native AUX display controller ready: idle1/2 -> zero; activity4 -> saved native brightness; GPU120Hz unchanged.");
    int previous=4;unsigned ticks=0,published=100;
    while(!stopped){
        if(write(heartbeat,"H",1)!=1){failed=1;break;}
        unsigned wanted=(unsigned)number(mailbox,"RequestedPercent");int power=power_reader();
        if(!sleep_protected() || !mode_matches() || linear_percent(&linear)){failed=1;break;}
        DisplayDecision d=display_decide(&policy,power,wanted,linear);
        if(d.error){printf("Display state/brightness gate failed: state=%d wanted=%u linear=%u\n",power,wanted,linear);failed=1;break;}
        if(d.wait){struct timespec pause={.tv_nsec=100000000};nanosleep(&pause,NULL);continue;}
        if(d.requeue){
            if(power_reader()!=4)continue;
            if(queue_native_percent(d.percent)){failed=1;break;}
        }
        uint8_t next=d.dark?0:level_for_percent(d.percent);
        offArmed=d.dark;
        int forceWake=previous<=3 && power==4;
        if(next!=current || forceWake){
            if(quick_state()){failed=1;break;}
            int written=write_level(next);
            if(written==2 && d.dark && power_reader()>=3){offArmed=0;previous=power;continue;}
            if(written){failed=1;break;}
            current=next;
            printf("Display state=%d AUX=%u/255 resume=%u%%\n",power,current,policy.resumePercent);
        }
        applied=d.dark?policy.resumePercent:d.percent;
        if(applied!=published || power!=previous){
            if(status(1,applied,0)){failed=1;break;}
            published=applied;
        }
        previous=power;ticks++;
        if(ticks%600==0)printf("Heartbeat: display=%d AUX=%u native=%u%%\n",power,current,applied);
        struct timespec pause={.tv_nsec=100000000};nanosleep(&pause,NULL);
    }
    offArmed=0;status(0,applied,failed?2:0);
    int restored=restore()==0;if(restored)status(0,100,failed?2:0);
    int guardFailed=finish_guard(pid,heartbeat,restored);
    printf("Display controller stopped: error=%d restore255=%s guardFinished=%s\n",failed,restored?"YES":"UNCONFIRMED",guardFailed?"NO":"YES");
    cleanup();IOObjectRelease(mailbox);close(lock);return failed || !restored || guardFailed?7:0;
}
