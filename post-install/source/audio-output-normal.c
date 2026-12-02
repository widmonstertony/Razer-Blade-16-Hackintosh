#include <CoreAudio/CoreAudio.h>
#include <CoreFoundation/CoreFoundation.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static OSStatus string_property(AudioObjectID id,AudioObjectPropertySelector sel,char *dst,size_t cap){
 AudioObjectPropertyAddress p={sel,kAudioObjectPropertyScopeGlobal,kAudioObjectPropertyElementMain};CFStringRef v=NULL;UInt32 n=sizeof(v);dst[0]=0;OSStatus s=AudioObjectGetPropertyData(id,&p,0,NULL,&n,&v);if(!s&&v){CFStringGetCString(v,dst,cap,kCFStringEncodingUTF8);CFRelease(v);}return s;
}
static UInt32 output_channels(AudioDeviceID id){
 AudioObjectPropertyAddress p={kAudioDevicePropertyStreamConfiguration,kAudioObjectPropertyScopeOutput,kAudioObjectPropertyElementMain};UInt32 n=0;if(AudioObjectGetPropertyDataSize(id,&p,0,NULL,&n)||!n)return 0;AudioBufferList *b=calloc(1,n);if(!b)return 0;UInt32 total=0;if(!AudioObjectGetPropertyData(id,&p,0,NULL,&n,b))for(UInt32 i=0;i<b->mNumberBuffers;i++)total+=b->mBuffers[i].mNumberChannels;free(b);return total;
}
static OSStatus set_value(AudioObjectID id,AudioObjectPropertySelector sel,AudioObjectPropertyScope scope,AudioObjectPropertyElement elem,const void *value,UInt32 size){
 AudioObjectPropertyAddress p={sel,scope,elem};Boolean yes=false;if(!AudioObjectHasProperty(id,&p))return kAudioHardwareUnknownPropertyError;OSStatus s=AudioObjectIsPropertySettable(id,&p,&yes);if(s||!yes)return s?s:kAudioHardwareIllegalOperationError;return AudioObjectSetPropertyData(id,&p,0,NULL,size,value);
}
int main(int argc,char **argv){
 int choose=argc==2&&!strcmp(argv[1],"--speaker");
 if(argc>2||(argc==2&&!choose&&strcmp(argv[1],"--list"))){fprintf(stderr,"Usage: audio-output --list | --speaker\n");return 1;}
 AudioObjectPropertyAddress p={kAudioHardwarePropertyDefaultOutputDevice,kAudioObjectPropertyScopeGlobal,kAudioObjectPropertyElementMain};AudioDeviceID original=0;UInt32 n=sizeof(original);OSStatus s=AudioObjectGetPropertyData(kAudioObjectSystemObject,&p,0,NULL,&n,&original);char uid[512],name[512];string_property(original,kAudioDevicePropertyDeviceUID,uid,sizeof(uid));printf("原默认输出：id=%u，UID=%s，读取状态=%d\n",original,uid,(int)s);
 p.mSelector=kAudioHardwarePropertyDevices;n=0;s=AudioObjectGetPropertyDataSize(kAudioObjectSystemObject,&p,0,NULL,&n);if(s){printf("读取音频列表失败：%d\n",(int)s);return 2;}AudioDeviceID *ids=calloc(1,n?n:4);if(!ids)return 2;s=AudioObjectGetPropertyData(kAudioObjectSystemObject,&p,0,NULL,&n,ids);if(s){free(ids);printf("读取音频设备失败：%d\n",(int)s);return 2;}
 unsigned count=n/sizeof(*ids),matches=0;AudioDeviceID speaker=0;printf("系统音频设备数量：%u\n",count);
 for(unsigned i=0;i<count;i++){char manufacturer[256];string_property(ids[i],kAudioObjectPropertyName,name,sizeof(name));string_property(ids[i],kAudioDevicePropertyDeviceUID,uid,sizeof(uid));string_property(ids[i],kAudioObjectPropertyManufacturer,manufacturer,sizeof(manufacturer));UInt32 channels=output_channels(ids[i]);printf("id=%u，名称=%s，厂商=%s，输出声道=%u，UID=%s\n",ids[i],name,manufacturer,channels,uid);
 if(channels&&((strstr(uid,"VoodooHDAEngine:pci8086,7a50:1")!=NULL)||(strstr(manufacturer,"Voodoo")&&strstr(name,"Speaker")))){speaker=ids[i];matches++;}}
 free(ids);if(!choose)return count?0:3;if(matches!=1){printf("未找到唯一的本机 VoodooHDA 内置扬声器，停止自动切换。\n");return 3;}
 s=set_value(kAudioObjectSystemObject,kAudioHardwarePropertyDefaultOutputDevice,kAudioObjectPropertyScopeGlobal,kAudioObjectPropertyElementMain,&speaker,sizeof(speaker));printf("选择默认扬声器：%d\n",(int)s);if(s)return 4;
 s=set_value(kAudioObjectSystemObject,kAudioHardwarePropertyDefaultSystemOutputDevice,kAudioObjectPropertyScopeGlobal,kAudioObjectPropertyElementMain,&speaker,sizeof(speaker));printf("选择系统提示音扬声器：%d\n",(int)s);
 Float32 volume=0.64f;UInt32 mute=0;int volumeOK=0;for(unsigned ch=0;ch<=2;ch++){OSStatus v=set_value(speaker,kAudioDevicePropertyVolumeScalar,kAudioObjectPropertyScopeOutput,ch,&volume,sizeof(volume));OSStatus m=set_value(speaker,kAudioDevicePropertyMute,kAudioObjectPropertyScopeOutput,ch,&mute,sizeof(mute));if(!v)volumeOK=1;printf("声道%u：音量设置=%d，取消静音=%d\n",ch,(int)v,(int)m);}
 if(!volumeOK)printf("此输出没有可写的标准音量接口，请在声音设置中核对音量。\n");p.mSelector=kAudioHardwarePropertyDefaultOutputDevice;n=sizeof(original);s=AudioObjectGetPropertyData(kAudioObjectSystemObject,&p,0,NULL,&n,&original);if(s||original!=speaker){printf("默认输出复核失败：%d\n",(int)s);return 4;}printf("默认输出复核通过。接下来播放扬声器测试音。\n");return 0;
}
