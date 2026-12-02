/* Narrow Lilu route for the installed NullMoth NVRM build.
 * The existing framebuffer continues to own AppleBacklightDisplay and its
 * brightness parameters. This route substitutes only NVRMBacklight's queue.
 * No ACPI, AUX, register, modeset or power I/O occurs in this kernel plugin.
 * Real AUX I/O is performed by the validated userspace controller. */
#include <Headers/plugin_start.hpp>
#include <Headers/kern_api.hpp>
#include <IOKit/IOUserClient.h>
#include <libkern/c++/OSData.h>
#include <libkern/c++/OSBoolean.h>
#include <libkern/c++/OSDictionary.h>
#include <libkern/c++/OSNumber.h>

static const char *paths[]={"/Library/Extensions/NVRM.kext/Contents/MacOS/NVRM"};
static KernelPatcher::KextInfo rmInfo={"com.nullmoth.NVRM",paths,1,{true,false,false,false,true}};
static mach_vm_address_t originalPlatform;
static IOLock *mailboxLock;

class BladeAUXMailbox : public IOService {
    OSDeclareDefaultStructors(BladeAUXMailbox)
public:
    IOReturn setProperties(OSObject *properties) override;
    IOReturn request(UInt32 percent);
};
OSDefineMetaClassAndStructors(BladeAUXMailbox,IOService)
static BladeAUXMailbox *mailbox;

static UInt32 value(IORegistryEntry *entry,const char *key) {
    OSObject *object=entry?entry->getProperty(key):nullptr;
    OSNumber *n=OSDynamicCast(OSNumber,object);
    if(n)return n->unsigned32BitValue();
    OSData *d=OSDynamicCast(OSData,object);
    UInt32 v=0;
    if(d && d->getLength()==4)memcpy(&v,d->getBytesNoCopy(),4);
    return v;
}
static bool expectedGPU(IOService *rm) {
    IORegistryEntry *pci=rm?rm->getProvider():nullptr;
    return pci && value(pci,"vendor-id")==0x10de && value(pci,"device-id")==0x2757;
}
static bool ensureMailbox(IOService *rm) {
    if(!mailboxLock)return false;
    IOLockLock(mailboxLock);
    if(mailbox){bool same=mailbox->getProvider()==rm;IOLockUnlock(mailboxLock);return same;}
    BladeAUXMailbox *m=OSTypeAlloc(BladeAUXMailbox);
    bool ok=m && m->init();
    if(ok){
        ok=m->setProperty("BladeAUXProtocol",1,32) && m->setProperty("RequestedPercent",100,32) &&
           m->setProperty("AppliedPercent",100,32) && m->setProperty("ControllerReady",false);
    }
    if(ok)ok=m->attach(rm);
    if(ok)ok=m->start(rm);
    if(!ok){if(m && m->getProvider())m->detach(rm);OSSafeReleaseNULL(m);IOLockUnlock(mailboxLock);return false;}
    m->setName("BladeAUXNativeMailbox");mailbox=m;
    IOLockUnlock(mailboxLock);
    m->registerService(kIOServiceSynchronous);
    IOLog("BladeAUXNative: native mailbox ready for AUO AUX controller; no firmware backlight probe\n");
    return true;
}
IOReturn BladeAUXMailbox::request(UInt32 percent) {
    if(percent>100)return kIOReturnBadArgument;
    if(percent<5)percent=5; /* existing NVRM handler also avoids zero */
    return setProperty("RequestedPercent",percent,32)?kIOReturnSuccess:kIOReturnNoMemory;
}
IOReturn BladeAUXMailbox::setProperties(OSObject *properties) {
    if(IOUserClient::clientHasPrivilege(current_task(),kIOClientPrivilegeAdministrator)!=kIOReturnSuccess)return kIOReturnNotPrivileged;
    OSDictionary *dict=OSDynamicCast(OSDictionary,properties);
    if(!dict || dict->getCount()<1 || dict->getCount()>3)return kIOReturnBadArgument;
    OSCollectionIterator *it=OSCollectionIterator::withCollection(dict);
    if(!it)return kIOReturnNoMemory;
    bool valid=true;
    while(OSSymbol *key=OSDynamicCast(OSSymbol,it->getNextObject())){
        OSObject *obj=dict->getObject(key);
        if(key->isEqualTo("ControllerReady"))valid=OSDynamicCast(OSBoolean,obj)!=nullptr;
        else if(key->isEqualTo("AppliedPercent")){
            OSNumber *n=OSDynamicCast(OSNumber,obj);valid=n && n->unsigned64BitValue()>=5 && n->unsigned64BitValue()<=100;
        }else if(key->isEqualTo("ControllerError")){
            OSNumber *n=OSDynamicCast(OSNumber,obj);valid=n && n->unsigned64BitValue()<=255;
        }else valid=false;
        if(!valid)break;
    }
    it->release();if(!valid)return kIOReturnBadArgument;
    it=OSCollectionIterator::withCollection(dict);if(!it)return kIOReturnNoMemory;
    while(OSSymbol *key=OSDynamicCast(OSSymbol,it->getNextObject())){
        if(!setProperty(key,dict->getObject(key))){it->release();return kIOReturnNoMemory;}
    }
    it->release();return kIOReturnSuccess;
}
static IOReturn wrappedPlatform(IOService *rm,const OSSymbol *fn,bool wait,void *p1,void *p2,void *p3,void *p4) {
    using Original=IOReturn (*)(IOService *,const OSSymbol *,bool,void *,void *,void *,void *);
    if(!fn || !fn->isEqualTo("NVRMBacklight") || !expectedGPU(rm))
        return reinterpret_cast<Original>(originalPlatform)(rm,fn,wait,p1,p2,p3,p4);
    if(!p1)return kIOReturnBadArgument;
    if(!ensureMailbox(rm))return kIOReturnNoMemory;
    UInt32 *percent=static_cast<UInt32 *>(p1);
    if(p2)return mailbox->request(*percent);
    *percent=value(mailbox,"AppliedPercent");
    if(*percent<5 || *percent>100)*percent=100;
    return kIOReturnSuccess;
}
static void loaded(void *,KernelPatcher &patcher,size_t index,mach_vm_address_t address,size_t size) {
    if(index!=rmInfo.loadIndex || originalPlatform)return;
    KernelPatcher::RouteRequest route("__ZN4NVRM20callPlatformFunctionEPK8OSSymbolbPvS3_S3_S3_",wrappedPlatform,originalPlatform);
    if(!patcher.routeMultiple(index,&route,1,address,size)){
        IOLog("BladeAUXNative: NVRM route failed, no native override installed\n");patcher.clearError();
    }else IOLog("BladeAUXNative: only NVRMBacklight routed to native AUX mailbox\n");
}
static const char *off[]={"-auxnativeoff"};
PluginConfiguration ADDPR(config) {
    xStringify(PRODUCT_NAME),parseModuleVersion(xStringify(MODULE_VERSION)),LiluAPI::AllowNormal,
    off,arrsize(off),nullptr,0,nullptr,0,KernelVersion::Tahoe,KernelVersion::Tahoe,
    [](){
        mailboxLock=IOLockAlloc();
        if(!mailboxLock){IOLog("BladeAUXNative: no lock; disabled\n");return;}
        if(lilu.onKextLoad(&rmInfo,1,loaded,nullptr)!=LiluAPI::Error::NoError)IOLog("BladeAUXNative: callback unavailable; disabled\n");
    }
};
