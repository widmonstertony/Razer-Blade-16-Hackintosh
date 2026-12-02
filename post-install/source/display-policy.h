#ifndef BLADE_DISPLAY_POLICY_H
#define BLADE_DISPLAY_POLICY_H
/* Pure display-idle policy. IODisplayWrangler4=on,3=dim,1/2=display idle.
 * State0 belongs to system sleep and is deliberately rejected. */
typedef struct {
    int previousPower;
    unsigned resumePercent,lastLinear,offSamples,wakeTicks;
} DisplayPolicy;
typedef struct {
    unsigned percent;
    int dark,wait,requeue,error;
} DisplayDecision;
static DisplayDecision display_decide(DisplayPolicy *s,int power,unsigned wanted,unsigned linear) {
    DisplayDecision d={0};
    if(power<1 || power>4 || wanted<5 || wanted>100 || linear<5 || linear>100){d.error=1;return d;}
    int justWoke=power==4 && s->previousPower!=4;
    // Preserve the last awake user setting across the OS's temporary dim/off
    // writes. On the wake edge it is replayed through the native API first.
    if(power==4 && !justWoke && linear!=s->lastLinear){s->resumePercent=linear;s->lastLinear=linear;}
    if(power<=2){
        s->offSamples++;s->wakeTicks=0;
        d.percent=s->resumePercent;d.dark=1;d.wait=s->offSamples<2;
    }else{
        s->offSamples=0;
        if(justWoke){s->wakeTicks=20;s->lastLinear=s->resumePercent;d.requeue=1;}
        if(power==4 && s->wakeTicks){
            d.percent=s->resumePercent;
            if(s->wakeTicks==1)d.requeue=1;
            s->wakeTicks--;
        }else{
            d.percent=wanted;
            if(power==4)s->resumePercent=wanted;
        }
    }
    s->previousPower=power;
    return d;
}
#endif
