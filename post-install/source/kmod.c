#include <mach/mach_types.h>
extern kern_return_t BladeAUXNative_kern_start(kmod_info_t *,void *);
extern kern_return_t BladeAUXNative_kern_stop(kmod_info_t *,void *);
KMOD_EXPLICIT_DECL(com.local.BladeAUXNative,"1.0.0",BladeAUXNative_kern_start,BladeAUXNative_kern_stop)
__private_extern__ kmod_start_func_t *_realmain=BladeAUXNative_kern_start;
__private_extern__ kmod_stop_func_t *_antimain=BladeAUXNative_kern_stop;
__private_extern__ int _kext_apple_cc=__APPLE_CC__;
