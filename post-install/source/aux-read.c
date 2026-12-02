/* Minimal read-only RM probe. NVIDIA ABI: open-gpu-kernel-modules 610.57.04
 * or 615.78.08 when NVIDIA_RM_615 is defined,
 * nvos.h, cl0080.h, ctrl0000gpu.h, ctrl0073system.h, ctrl0073dp.h.
 * No modeset, GPU reset, DPCD write or ACPI invocation is implemented. */
#include <IOKit/IOKitLib.h>
#include <CoreFoundation/CoreFoundation.h>
#include <mach/mach.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <stddef.h>

typedef struct { uint32_t root,parent,object,cls; uint64_t params; uint32_t size,status; } Alloc;
typedef struct { uint32_t client,object,cmd,flags; uint64_t params; uint32_t size,status; } Control;
typedef struct { uint32_t root,parent,object,status; } Free;
typedef struct { uint32_t device,share,targetClient,targetDevice,flags; uint64_t vaSize,vaStart,vaLimit; uint32_t vaMode; } Device;
#ifdef NVIDIA_RM_615
/* 615 added the output-only staleSorIndex after displayId. */
typedef struct { uint32_t subdevice,head,flags,display,staleSorIndex; } Active;
#else
typedef struct { uint32_t subdevice,head,flags,display; } Active;
#endif
typedef struct { uint32_t subdevice,flags,count; } Heads;
typedef struct { uint32_t subdevice,flags,mask,retryMs; } Connected;
typedef struct { uint32_t subdevice,mask; } Boot;
typedef struct { uint32_t subdevice,display,size,flags; uint8_t data[2048]; } Edid;
typedef struct { uint32_t subdevice,internal,available; } Internal;
typedef struct { uint32_t subdevice,display,brightness; uint8_t uncalibrated,type; } Brightness;
typedef struct { uint32_t subdevice,display; uint8_t addressOnly; uint32_t cmd,address; uint8_t data[16]; uint32_t size,reply,retryMs; } Aux;
_Static_assert(sizeof(Alloc)==32 && offsetof(Alloc,params)==16,"NVOS21 ABI");
_Static_assert(sizeof(Control)==32 && offsetof(Control,params)==16,"NVOS54 ABI");
_Static_assert(sizeof(Free)==16 && sizeof(Device)==56,"NVOS00/NV0080 ABI");
#ifdef NVIDIA_RM_615
_Static_assert(sizeof(Active)==20,"615.78.08 active-display control ABI");
#else
_Static_assert(sizeof(Active)==16,"610.57.04 active-display control ABI");
#endif
_Static_assert(sizeof(Internal)==12 && sizeof(Brightness)==16,"display control ABI");
_Static_assert(sizeof(Heads)==12 && sizeof(Connected)==16 && sizeof(Boot)==8 && sizeof(Edid)==2064,"610.57.04 routing/EDID ABI");
_Static_assert(sizeof(Aux)==48 && offsetof(Aux,cmd)==12 && offsetof(Aux,data)==20,"AUX ABI");

static io_connect_t conn;
static uint32_t root;
static uint64_t number(io_registry_entry_t entry, const char *key) {
    CFStringRef k=CFStringCreateWithCString(NULL,key,kCFStringEncodingUTF8);
    CFTypeRef v=IORegistryEntryCreateCFProperty(entry,k,NULL,0); CFRelease(k);
    uint64_t n=0;
    if(v && CFGetTypeID(v)==CFNumberGetTypeID()) CFNumberGetValue(v,kCFNumberSInt64Type,&n);
    else if(v && CFGetTypeID(v)==CFDataGetTypeID() && CFDataGetLength(v)>=4) memcpy(&n,CFDataGetBytePtr(v),4);
    if(v) CFRelease(v);
    return n;
}
static io_service_t unique(const char *cls) {
    io_iterator_t it=0; io_service_t one=0,other=0;
    if(IOServiceGetMatchingServices(kIOMainPortDefault,IOServiceMatching(cls),&it)) return 0;
    one=IOIteratorNext(it); other=IOIteratorNext(it);
    if(other){IOObjectRelease(other);IOObjectRelease(one);one=0;}
    IOObjectRelease(it); return one;
}
static io_service_t probe_panel_service(void) {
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
static kern_return_t esc(uint32_t cmd,void *p,size_t n) {
    uint64_t scalar=cmd; size_t out=n;
    kern_return_t r=IOConnectCallMethod(conn,1,&scalar,1,p,n,NULL,NULL,p,&out);
    if(!r && out!=n) return kIOReturnBadArgument;
    return r;
}
static uint32_t allocate(uint32_t parent,uint32_t cls,void *params,uint32_t size) {
    Alloc p={.root=root,.parent=parent,.object=cls==0x41?0:(cls==0x80?0x5b000001:0x5b000002),.cls=cls,.params=(uint64_t)(uintptr_t)params,.size=size,.status=UINT32_MAX};
    kern_return_t r=esc(0x2b,&p,sizeof(p));
    printf("ALLOC class=0x%x IOKit=0x%x RM=0x%x handle=0x%x\n",cls,r,p.status,p.object);
    return r||p.status?0:p.object;
}
static int control(uint32_t object,uint32_t cmd,void *params,uint32_t size) {
    /* All allowed commands query state; AUX is additionally locked to native reads below. */
    if(cmd!=0x204 && cmd!=0x730102 && cmd!=0x73010c && cmd!=0x730108 && cmd!=0x73011e && cmd!=0x730116 && cmd!=0x730245 && cmd!=0x730291 && cmd!=0x731341) return 1;
    if(cmd==0x731341){
        if(size!=sizeof(Aux))return 1;
        const Aux *a=params;
        int block=a->size==15 && (a->address==0 || a->address==0x700 || a->address==0x710 || a->address==0x720);
        int single=a->size==0 && ((a->address>=0x700 && a->address<=0x703) || (a->address>=0x720 && a->address<=0x727));
        if(a->cmd!=9 || a->addressOnly || (!block && !single))return 1;
    }
    Control p={.client=root,.object=object,.cmd=cmd,.params=(uint64_t)(uintptr_t)params,.size=size,.status=UINT32_MAX};
    kern_return_t r=esc(0x2a,&p,sizeof(p));
    printf("CONTROL cmd=0x%x bytes=%u IOKit=0x%x RM=0x%x\n",cmd,size,r,p.status);
    if(!r && p.status==0x1b) puts("RM状态0x1b=NV_ERR_INSUFFICIENT_PERMISSIONS；不是硬件不支持的返回码。");
    return r||p.status?1:0;
}
static void cleanup(void) {
    if(conn && root){Free p={.root=root,.parent=root,.object=root,.status=UINT32_MAX};
        kern_return_t r=esc(0x29,&p,sizeof(p));printf("FREE own client IOKit=0x%x RM=0x%x\n",r,p.status);}
    if(conn) IOServiceClose(conn);
    conn=0;root=0;
}
static int aux_read(uint32_t displayObject,uint32_t display,uint32_t address) {
    if(address!=0 && address!=0x700 && address!=0x710 && address!=0x720) return 1;
    Aux p={.display=display,.cmd=9,.address=address,.size=15}; /* AUX/native + READ. Input size is n-1. */
    int failed=control(displayObject,0x731341,&p,sizeof(p));
    printf("DPCD address=0x%03x reply=0x%x count=%u retry=%u data=",address,p.reply,p.size,p.retryMs);
    if(!failed && !p.reply && p.size==16) for(unsigned i=0;i<16;i++) printf("%02x",p.data[i]);
    else printf("UNAVAILABLE");
    putchar('\n');
    return failed||p.reply||p.size!=16;
}
static int aux_single(uint32_t object,uint32_t display,uint32_t address,unsigned pass) {
    Aux p={.display=display,.cmd=9,.address=address,.size=0,.reply=UINT32_MAX};
    memset(p.data,0xa5,sizeof(p.data));
    int failed=control(object,0x731341,&p,sizeof(p));
    printf("DPCD-SINGLE pass=%u address=0x%03x reply=0x%x count=%u data=",pass,address,p.reply,p.size);
    if(!failed && !p.reply && p.size==1) printf("%02x",p.data[0]);
    else printf("UNAVAILABLE");
    putchar('\n');
    return failed || p.reply || p.size!=1;
}
int main(int argc,char **argv) {
    if(argc==2 && !strcmp(argv[1],"--layout")){
#ifdef NVIDIA_RM_615
        puts("NVIDIA 615.78.08: NVOS21=32 NVOS54=32 NV0080=56 ACTIVE=20 HEADS=12 CONNECTED=16 BOOT=8 EDID=2064 INTERNAL=12 BRIGHTNESS=16 AUX=48 native-read-command=9");
#else
        puts("NVIDIA 610.57.04: NVOS21=32 NVOS54=32 NV0080=56 ACTIVE=16 HEADS=12 CONNECTED=16 BOOT=8 EDID=2064 INTERNAL=12 BRIGHTNESS=16 AUX=48 native-read-command=9");
#endif
        return 0;
    }
    int detail=argc==2 && !strcmp(argv[1],"--read-detail");
    if(argc!=2 || (strcmp(argv[1],"--read") && !detail)){fprintf(stderr,"Usage: aux-read --read | --read-detail | --layout\n");return 2;}
    setvbuf(stdout,NULL,_IOLBF,0);
    puts("AUX只读探测第3版：枚举全部head、读取连接缓存、核对AUO面板EDID后读AUX。");
    io_service_t panel=probe_panel_service(),fb=unique("NVRMNVDAFramebuffer"),rm=unique("NVRM");
    if(!panel||!fb||!rm){fprintf(stderr,"没有唯一匹配的当前面板/帧缓冲/NVRM，停止。\n");if(panel)IOObjectRelease(panel);if(fb)IOObjectRelease(fb);if(rm)IOObjectRelease(rm);return 3;}
    uint64_t vendor=number(panel,"DisplayVendorID"),product=number(panel,"DisplayProductID");
    CFTypeRef panelData=IORegistryEntryCreateCFProperty(panel,CFSTR("IODisplayEDID"),NULL,0);
    uint8_t expectedEdid[128]={0};
    int haveEdid=panelData && CFGetTypeID(panelData)==CFDataGetTypeID() && CFDataGetLength(panelData)>=128;
    if(haveEdid)memcpy(expectedEdid,CFDataGetBytePtr(panelData),sizeof(expectedEdid));
    if(panelData)CFRelease(panelData);
    uint64_t clock=number(fb,"IOFBCurrentPixelClock"),pixels=number(fb,"IOFBCurrentPixelCountReal");
    io_registry_entry_t pci=0; IORegistryEntryGetParentEntry(rm,kIOServicePlane,&pci);
    uint64_t gpuVendor=pci?number(pci,"vendor-id"):0,gpuDevice=pci?number(pci,"device-id"):0;
    printf("Panel=%04llx:%04llx GPU=%04llx:%04llx clock=%llu pixels=%llu\n",vendor,product,gpuVendor,gpuDevice,clock,pixels);
    IOObjectRelease(panel);IOObjectRelease(fb);if(pci)IOObjectRelease(pci);
    if(!haveEdid||vendor!=0x6af||product!=0x8ea6||gpuVendor!=0x10de||gpuDevice!=0x2757||clock!=1206000000||pixels!=10048000){puts("硬件、EDID或120Hz模式不符，停止探测。");IOObjectRelease(rm);return 4;}
    kern_return_t kr=IOServiceOpen(rm,mach_task_self(),0,&conn);IOObjectRelease(rm);
    printf("IOServiceOpen NVRM=0x%x\n",kr);
    if(kr){puts("当前会话不能打开驱动接口；请从正常桌面终端运行，不代表显卡故障。");return 5;}
    root=allocate(0,0x41,NULL,0);
    if(!root){cleanup();return 6;}
    uint32_t devices=0;
    if(control(root,0x204,&devices,sizeof(devices))||!devices||(devices&(devices-1))){puts("不是唯一NVIDIA设备，停止。");cleanup();return 7;}
    Device d={.device=(uint32_t)__builtin_ctz(devices),.vaMode=2};
    uint32_t device=allocate(root,0x80,&d,sizeof(d));
    uint32_t displayObject=device?allocate(device,0x73,NULL,0):0;
    if(!displayObject){cleanup();return 8;}
    Heads heads={0}; uint32_t activeMask=0;
    if(!control(displayObject,0x730102,&heads,sizeof(heads)) && heads.count>0 && heads.count<=8){
        printf("RM head count=%u\n",heads.count);
        for(uint32_t head=0;head<heads.count;head++){
            Active active={.head=head};
            int failed=control(displayObject,0x73010c,&active,sizeof(active));
            printf("Active head=%u displayId=0x%x query=%s\n",head,active.display,failed?"FAILED":"OK");
            if(!failed)activeMask|=active.display;
        }
    }else puts("RM没有返回有效head数量；继续读取连接缓存。");
    Connected connected={.flags=0x31,.mask=UINT32_MAX};
    int connectionFailed=control(displayObject,0x730108,&connected,sizeof(connected));
    printf("Cached connected mask=0x%x query=%s\n",connected.mask,connectionFailed?"FAILED":"OK");
    Boot boot={0};
    int bootFailed=control(displayObject,0x73011e,&boot,sizeof(boot));
    printf("Boot display mask=0x%x query=%s\n",boot.mask,bootFailed?"FAILED":"OK");
    Internal internal={0};
    if(!control(displayObject,0x730116,&internal,sizeof(internal))) printf("Internal mask=0x%x available=0x%x\n",internal.internal,internal.available);
    uint32_t candidates=!connectionFailed?connected.mask:activeMask;
    if(!candidates && !bootFailed)candidates=boot.mask;
    if(!candidates || __builtin_popcount(candidates)>8){puts("没有可安全核对的显示候选，停止，不猜测displayId。");cleanup();return 9;}
    uint32_t selected=0;unsigned matches=0;
    for(uint32_t mask=candidates;mask;mask&=mask-1){
        uint32_t id=mask&(~mask+1);
        Edid e={.display=id,.flags=1}; /* COPY_CACHE: no forced re-read or ACPI access. */
        int failed=control(displayObject,0x730245,&e,sizeof(e));
        int match=!failed && e.size>=128 && e.size<=sizeof(e.data) && !memcmp(e.data,expectedEdid,128);
        printf("Cached EDID displayId=0x%x bytes=%u AUO-base-match=%s\n",id,e.size,match?"YES":"NO");
        if(match){selected=id;matches++;}
    }
    if(matches!=1){puts("没有唯一匹配当前AUO面板EDID的显示标识，停止，不读取AUX。");cleanup();return 9;}
    printf("Verified AUO displayId=0x%x activeMask=0x%x\n",selected,activeMask);
    Brightness b={.display=selected,.type=1};
    if(!control(displayObject,0x730291,&b,sizeof(b))) printf("RM brightness=%u%%\n",b.brightness);
    unsigned failures=0;
    const uint32_t addresses[]={0,0x700,0x710,0x720};
    for(unsigned i=0;i<4;i++) failures+=(unsigned)aux_read(displayObject,selected,addresses[i]);
    if(detail){
        puts("逐字节重复复核eDP能力、模式、亮度及位宽；仍只读，不试写范围未知的背光。");
        const uint32_t singles[]={0x700,0x701,0x702,0x703,0x720,0x721,0x722,0x723,0x724,0x725,0x726,0x727};
        for(unsigned pass=1;pass<=2;pass++)
            for(unsigned i=0;i<sizeof(singles)/sizeof(singles[0]);i++) failures+=(unsigned)aux_single(displayObject,selected,singles[i],pass);
    }
    cleanup();
    printf("AUX只读完成，失败块=%u；没有写入背光、显示模式或电源状态。\n",failures);
    return failures?10:0;
}
