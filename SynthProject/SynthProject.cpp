#include "daisy_seed.h"
#include "daisysp.h"
#include <array>
#include <string>

#include "samplebuffer.h"

#include "reverbsc.h"
#include "delayline.h"
#include "compressor.h"
#include "bitcrush.h"

#include "pitchshifter.h"

#include "cmath"
#include "cstdlib" // for rand()


using namespace daisy;
using namespace daisysp;

DaisySeed hw;
MidiUartHandler midi;

// These classes are necessary for interacting with FatFS
SdmmcHandler sd;
FatFSInterface fsi;
FIL file;

// Powers of two are best for this data buffer to keep QSPI
// writes aligned to the sectors.
#define DATA_BUFFER_LEN 4096
uint8_t sd_data_buffer[DATA_BUFFER_LEN];

// You can find the information on the QSPI's length
// in the linker scripts, among other places
#define QSPI_LEN     0x00800000U

#define SECTOR_SIZE  65536

#define SAMPLE_RATE 48000
// Sample definitions

#define CLIP_SAMPLE_LENGTH 10 // in seconds
#define PROJECT_SAMPLE_LENGTH 75 // in seconds
#define CLIP_SAMPLER_BUFFER_SIZE (SAMPLE_RATE * CLIP_SAMPLE_LENGTH)
#define PROJECT_SAMPLER_BUFFER_SIZE (SAMPLE_RATE * PROJECT_SAMPLE_LENGTH)

#define DELAY_MAX_S 5.f
#define DELAY_MAX static_cast<size_t>(48000 * DELAY_MAX_S)

#define BUFF_SIZE 3

// Engine types
#define SYNTH 0
#define DRUMS 1
#define SAMPLER 2

// FILTER TYPES
#define LOW 0
#define HIGH 1
#define BAND 2
#define NOTCH 3
#define PEAK 4
uint8_t filters[5] = {0,1,2,3,4};

// LFO TARGETS
#define A_VOL 1
#define B_VOL 2
#define C_VOL 3
#define D_VOL 4
#define E_VOL 5
#define F_VOL 6
#define G_VOL 7
#define H_VOL 8
#define I_VOL 9
#define J_VOL 10
#define K_VOL 11
#define L_VOL 12
#define M_VOL 13
#define N_VOL 14
#define O_VOL 15
#define P_VOL 16
#define Q_VOL 17
#define R_VOL 18
#define S_VOL 19
#define T_VOL 20
#define U_VOL 21
#define V_VOL 22
#define W_VOL 23
#define X_VOL 24
#define Y_VOL 25
#define Z_VOL 26

#define A_PAN 27
#define B_PAN 28
#define C_PAN 29
#define D_PAN 30
#define E_PAN 31
#define F_PAN 32
#define G_PAN 33
#define H_PAN 34
#define I_PAN 35
#define J_PAN 36
#define K_PAN 37
#define L_PAN 38
#define M_PAN 39
#define N_PAN 40
#define O_PAN 41
#define P_PAN 42
#define Q_PAN 43
#define R_PAN 44
#define S_PAN 45
#define T_PAN 46
#define U_PAN 47
#define V_PAN 48
#define W_PAN 49
#define X_PAN 50
#define Y_PAN 51
#define Z_PAN 52

#define PITCH 53
#define WAVEFORM 54
#define START 55
#define STOP 56
#define VOL 57
#define PAN 58
#define FILTERCUTOFF 59
#define FILTERRESONANCE 60
#define FILTERENVAMOUNT 61
#define FILTERA 62
#define FILTERD 63
#define FILTERS 64
#define FILTERR 65
#define LFORATE 66 // possible to target several things so ok to target lfo param themselves
#define LFOTYPE 67
#define LFOAMOUNT 68
#define AMPA 69
#define AMPD 70
#define AMPS 71
#define AMPR 72
#define FX1 73
#define FX2 74
#define FX3 75
#define FX4 76


// FX TYPES
#define COMP 0
#define OVERD 1
#define PHASER 2
#define CHORUS 3

#define RED 4
#define RESO 5
#define DELAY 6

#define REV 7


/* Effects Path :

INPUT
    │
    ├──→ COMPRESSOR → OVERDRIVE → PHASER → CHORUS →┐
    │                                              ├─→ REVERB → OUTPUT
    └──→ RED → RESONANCE → DELAY →──────────-----──┘

*/


uint8_t waveforms[8] = {0,1,2,3,4,5,6,7};

uint32_t last_time_random=0;
uint32_t last_time_sfx[8]={0};

uint32_t last_time_play_project = 0;
uint32_t last_time_rec_project = 0;
uint32_t last_time_loop_project = 0;
uint32_t last_time_startstop_project = 0;
uint32_t last_time_reinit_startstop_project = 0;
bool not_released_for_inf_loop_project=false;
uint32_t last_time_loop_released_project = 0;

uint32_t last_time_play_clip = 0;
uint32_t last_time_rec_clip = 0;
uint32_t last_time_loop_clip = 0;
uint32_t last_time_startstop_clip = 0;
uint32_t last_time_reinit_startstop_clip = 0;

uint32_t last_time_filtertype_clip = 0;

uint32_t last_time_pedal = 0;

uint32_t latency = 150; // in ms
uint32_t infloop_latency = 1000; // in ms - time pressing letter + loop to activate inf loop
uint32_t encoder_selector_latency = 200; // in ms
uint32_t encoder_filter_latency = 500;

uint32_t now=0;

float vol[3]={75,75,75}; // SYNTH, DRUMS, SAMPLER - max 150 instead of 100 to boost SAMPLER
float pan[3]={0,0,0};
float synth_freq = 440; // in Hz

// a bit more complex for drums ? (custom paning)

int headphones_vol = 0; // 0 to 100%
int speakers_vol = 0; // 0 to 100%

class clip{
    public:
        int vol=100; // 50 to 150 bcs id like it to be in middle and the same as whats heard before recording (=100/100)
        int pan=0; // -50 to 50
        int pitchshift=0; // in semi tones | not the same as in source section bcs its the pitch of the clip recording

        bool not_released_for_inf_loop=false; // if letter released stop counting for road to inf loop
        uint32_t last_time_loop_released_clip=0;
        
        bool random=false;
    };

// Source section
int enginetype=SYNTH;
int waveform=0;
bool playing_direct=false;
int synth_pitchshift=0;
int drums_pitchshift=0;
int sampler_pitchshift=0;

PitchShifter ps;
Oscillator osc;

//WhiteNoise noise;

// Amp section (for enveloppe of synth/drums/SAMPLERr)

int ampA=10; // from 0 to 100%     
int ampD=30; // from 0 to 100%     
int ampS=50; // from 0 to 100%     
int ampR=30; // from 0 to 100%

AdEnv env;
//Adsr ADSR;

// Filter section

int filtercutoff=100;// from 0 to 100%        
int filtertype=LOW;
int filterres=0; // from 0 to 100%
int filterenvamount=0; // from 0 to 100%
int filterA=10;     // from 0 to 100%
int filterD=80;     // from 0 to 100%
int filterS=50;     // from 0 to 100%
int filterR=30;     // from 0 to 100%

Svf filter;
Adsr filterADSR;

// LFO section

int lforate=0; // 0 to 100%
int lfotype=0;
int lfoamount=0; // 0 to 100%
int lfo_targets[10] = {0};

Oscillator lfo;

// Effects section
int one=0; // 0 to 100%
int two=0; // 0 to 100%
int three=0; // 0 to 100%
int four=0; // 0 to 100%

Compressor comp;
Overdrive over; // will do for the amp simulator
Phaser phas;
Chorus chor; //           <----      possibility to compute l and r separetely 
Bitcrush red;
Resonator res;
DelayLine<float, DELAY_MAX> DSY_SDRAM_BSS delMems[2];
struct Delay
{
    DelayLine<float, DELAY_MAX> *del;
    float                        currentDelay;
    float                        delayTarget;

    float Process(float feedback, float in)
    {
        //set delay times
        fonepole(currentDelay, delayTarget, .0002f);
        del->SetDelay(currentDelay);

        float read = del->Read();
        del->Write((feedback * read) + in);

        return read;
    }
};
Delay delay[2];

ReverbSc DSY_SDRAM_BSS rev;

bool sfx_state[8]={false};
int last_sfx_pressed=8;

// if you modify those init values, you should also modify them in UpdateParameters, when suppr is pressed to reinit

//int revfeedback=97; // 0 to 100%
int revlpfreq=93; // 0 to 100%    | 93 % ~ 10000 Hz of Init() 
int revamount = 20; // 0 to 100%

int delaytimel=80; // 0 to 100 % - in samples
int delaytimer=80; // 0 to 100 % - in samples
int delayfeedback=40; // 0 to 100 %
int delayamount=50; // 0 to 100 %

int chorusdelay=0; // 0 to 100%
int choruslfofreq=0; // 0 to 100% = SAMPLER_rate/2
int choruslfodepth=0; // 0 to 100%
int chorusfeedbacklr=0; // 0 to 100%

int phaserpoles=1; // 1 to 8
int phaserlfofreq=0; // 0 to 100%
int phaserfreq=0; // 0 to 100%
int phaserfeedback=0; // 0 to 100%

int compthreshold=0; // -80 to 0 dB
int compratio=0; // 1 to 40
int compattack=0; // 1 to 10 000 ms ?
int comprelease=0; // 1 to 10 000 ms ?

int drive=0; // 0 to 100%

int resfreq=50; // 0 to 100%
int resbrightness=0; // 0 to 100%
int resdamping=0; // 0 to 100%
int resstructure=0; // 0 to 100%

int redbitdepth=0; // 0 to 100%
int redcrushrate=100; // 0 to 100%
int redamount=50; // 0 to 100%


clip a;
clip b;
clip c;
clip d;
clip e;
clip f;
clip g;
clip h;
clip i;
clip j;
clip k;
clip l;
clip m;
clip n;
clip o;
clip p;
clip q;
clip r;
clip s;
clip t;
clip u;
clip v;
clip w;
clip x;
clip y;
clip z;
clip clips[26]={a,b,c,d,e,f,g,h,i,j,k,l,m,n,o,p,q,r,s,t,u,v,w,x,y,z};

std::array<SampleBuffer<CLIP_SAMPLER_BUFFER_SIZE>, 26> DSY_SDRAM_BSS clip_buffers;

int projectloopcount_toinf=0;

int projectvol = 50; // 0 to 150% ?
int projectpan = 0; // -50 to 50
int projectpitchshift=0; // in semi tones | not the same as in source section bcs its the pitch of the project recording

SampleBuffer<PROJECT_SAMPLER_BUFFER_SIZE> DSY_SDRAM_BSS project_buffer;

struct DictionaryEntry
{
    const char* name;
    int value;
    int previous_value;
};

DictionaryEntry phy_ctrl[]{

    // INPUT AND SPEAKERS LVL                           n° | channel, ccnumber (not regular bcs some cc are conventionally used for smthing else)
    {"headphoneslvl",75,0},                          // 1  | 1, 3
    {"speakerslvl",75,0},                            // 2  | 1, 9

    //ENCODERS (only stores direction - ie ±1)

    {"pitch",0,0},                                   // 3  | 1,14
    {"waveform",0,0},                                // 4  | 1,15
    {"startstop",0,0},                               // 5  | 1,20
    {"volpan",0,0},                                  // 6  | 1,21
    {"filterCutoff",0,0},                            // 7  | 1,22
    {"filterRes",0,0},                               // 8  | 1,23
    {"filterEnvamount",0,0},                         // 9  | 1,24
    {"filterA",0,0},                                 // 10 | 1,25
    {"filterD",0,0},                                 // 11 | 1,26
    {"filterS",0,0},                                 // 12 | 1,27
    {"filterR",0,0},                                 // 13 | 1,28
    {"lfoRate",0,0},                                 // 14 | 1,29
    {"lfoType",0,0},                                 // 15 | 1,30
    {"lfoAmount",0,0},                               // 16 | 1,31
    {"ampA",0,0},                                    // 17 | 1,85
    {"ampD",0,0},                                    // 18 | 1,86
    {"ampS",0,0},                                    // 19 | 1,87
    {"ampR",0,0},                                    // 20 | 1,89
    {"1knob",0,0},                                   // 21 | 1,90
    {"2knob",0,0},                                   // 22 | 1,102
    {"3knob",0,0},                                   // 23 | 1,103
    {"4knob",0,0},                                   // 24 | 1,104

    // BUTTONS
    {"project", 0, 0},                               // 25 | 1,105
    {"play", 0, 0},                                  // 26 | 1,106
    {"stop", 0, 0},                                  // 27 | 1,107
    {"rec", 0, 0},                                   // 28 | 1,108
    {"synth", 0, 0},                                 // 29 | 1,109
    {"drums", 0, 0},                                 // 30 | 1,110
    {"sampler", 0, 0},                               // 31 | 1,111
    {"loop", 0, 0},                                  // 32 | 1,112
    {"random", 0, 0},                                // 33 | 1,113
    {"A", 0, 0},                                     // 34 | 1,114
    {"B", 0, 0},                                     // 35 | 1,115
    {"C", 0, 0},                                     // 36 | 1,116
    {"D", 0, 0},                                     // 37 | 1,117
    {"E", 0, 0},                                     // 38 | 1,118
    {"F", 0, 0},                                     // 39 | 1,119
    {"G", 0, 0},                                     // 40 | 2, 3
    {"H", 0, 0},                                     // 41 | 2, 9
    {"I", 0, 0},                                     // 42 | 2,14
    {"J", 0, 0},                                     // 43 | 2,15
    {"K", 0, 0},                                     // 44 | 2,20
    {"L", 0, 0},                                     // 45 | 2,21
    {"M", 0, 0},                                     // 46 | 2,22
    {"N", 0, 0},                                     // 47 | 2,23
    {"O", 0, 0},                                     // 48 | 2,24
    {"P", 0, 0},                                     // 49 | 2,25
    {"Q", 0, 0},                                     // 50 | 2,26
    {"R", 0, 0},                                     // 51 | 2,27
    {"S", 0, 0},                                     // 52 | 2,28
    {"T", 0, 0},                                     // 53 | 2,29
    {"U", 0, 0},                                     // 54 | 2,30
    {"V", 0, 0},                                     // 55 | 2,31
    {"W", 0, 0},                                     // 56 | 2,85
    {"X", 0, 0},                                     // 57 | 2,86
    {"Y", 0, 0},                                     // 58 | 2,87
    {"Z", 0, 0},                                     // 59 | 2,89
    {"targetlfo", 0, 0},                             // 60 | 2,90
    {"suppr", 0, 0},                                 // 61 | 2,102
    {"1button", 0, 0},                               // 62 | 2,103
    {"2button", 0, 0},                               // 63 | 2,104
    {"3button", 0, 0},                               // 64 | 2,105
    {"4button", 0, 0},                               // 65 | 2,106
    {"5button", 0, 0},                               // 66 | 2,107
    {"6button", 0, 0},                               // 67 | 2,108
    {"7button", 0, 0},                               // 68 | 2,109
    {"8button", 0, 0},                               // 69 | 2,110
    {"leftarrow", 0, 0},                             // 70 | 2,111
    {"rightarrow", 0, 0},                            // 71 | 2,112
    {"magicsource", 0, 0},                           // 72 | 2,113
    {"magicfilter", 0, 0},                           // 73 | 2,114
    {"magiclfo", 0, 0},                              // 74 | 2,115
    {"magicamp", 0, 0},                              // 75 | 2,116
    {"magicfx", 0, 0},                               // 76 | 2,117

    {"cutoffclic", 0, 0},                            // 77 | 2,118
    {"startstopclic", 0, 0},                         // 78 | 2,119
    {"volpanclic", 0, 0}                             // 79 | 3, 3
};

int sc=0; // selected clip (i know there can be several, but only one set of knobs and shit so there should be one clip selected)
int sp=0;

int in_lfo_targets_list(int k){
    for (int i=0;i<10;i++){
        if (lfo_targets[i]==k){
            return i; // index of the target in the list
        }
    }
    return 10; // not in the list
}

void UpdateParameters(int sc, int sp){

    headphones_vol = phy_ctrl[0].value;
    speakers_vol = phy_ctrl[1].value;

    // unique set of instrument for this first version of synth - so put here instead of in clip mode
    if (phy_ctrl[28].value){ // synth
        enginetype=SYNTH;
        osc.SetWaveform(waveforms[waveform]);
    }
    else if (phy_ctrl[29].value){ // drums
        enginetype=DRUMS;
    }
    else if (phy_ctrl[30].value){ // SAMPLER
        enginetype=SAMPLER;
    }

    // VOL PAN on active engine
    if (phy_ctrl[5].value==1){ // volpan knob increase
        if (phy_ctrl[78].value){ // pan mode
            if (pan[enginetype]<50){pan[enginetype]+=5;}
        }
        else{ // vol mode
            if (vol[enginetype]<300){vol[enginetype]+=5;}
        }
    }
    else if (phy_ctrl[5].value==-1){ // volpan knob decrease
        if (phy_ctrl[78].value){ // pan mode
            if (pan[enginetype]>-50){pan[enginetype]-=5;}
        }
        else{ // vol mode
            if (vol[enginetype]>0){vol[enginetype]-=5;}
        }
    }

    // INPUT PITCH
    if (phy_ctrl[30].value){ // SAMPLER button pressed
        if (phy_ctrl[25].value){ // play pressed
            playing_direct=true;
        }
        else if (phy_ctrl[26].value){ // stop pressed
            playing_direct=false;
        }

        if (phy_ctrl[2].value==1){ // pitch knob increase
            if(sampler_pitchshift<50){sampler_pitchshift+=1;}
        }
        else if (phy_ctrl[2].value==-1){ // pitch knob decrease
            if (sampler_pitchshift>-50){sampler_pitchshift-=1;}
        }
    }

    // SYNTH WAVEFORM AND PITCH
    if (enginetype==SYNTH){
        // to set waveform for synth
        if (phy_ctrl[3].value==1){
            if (waveform==7){waveform=0;}
            else {waveform+=1;}
            osc.SetWaveform(waveforms[waveform]);
        }
        else if (phy_ctrl[3].value==-1){
            if (waveform==0) {waveform=7;}
            else {waveform-=1;}
            osc.SetWaveform(waveforms[waveform]);
        }

        if (phy_ctrl[2].value==1){ // pitch knob increase
            if(synth_pitchshift<50){synth_pitchshift+=1;}
        }
        else if (phy_ctrl[2].value==-1){ // pitch knob decrease
            if (synth_pitchshift>-50){synth_pitchshift-=1;}
        }
    }

    
    // DRUMS VOL AND PAN AND PITCH
    // [TO BE IMPLEMENTED]

    
    if (phy_ctrl[32].value){ // random
        if (now-last_time_random>latency){
            if (enginetype==SAMPLER){ // if SAMPLER => random start stop
                clip_buffers[sc].ResetStartStop();
                int start=clip_buffers[sc].GetValues(1)/100*(rand()%100);
                int stop=clip_buffers[sc].GetValues(1)/100*(rand()%100);
                clip_buffers[sc].Trim(2,1, start, stop); // 0 = nothing , 1 = substract, 2 = add
            }
            else if (enginetype==SYNTH){
                waveform=rand()%8; // 0,1,2,3,4,5,6,7
                // [INSERT OTHER PARAMETERS TO RANDOMIZE]
            }
            else if (enginetype==DRUMS){
                // [INSERT OTHER PARAMETERS TO RANDOMIZE]

            }
            last_time_random =System::GetNow();
        }
    }

    if (phy_ctrl[60].value && phy_ctrl[71].value){ // suppr + magicsource => reset everything in source section
        if (enginetype==SYNTH){
            waveform=0;
            osc.SetWaveform(waveforms[waveform]);
            synth_pitchshift=0;
        }
        else if (enginetype==DRUMS){
            // [TO BE COMPLETED]
            drums_pitchshift=0;
        }
        else if (enginetype==SAMPLER){
            sampler_pitchshift=0;
        }
        project_buffer.ResetStartStop();
        clip_buffers[sc].ResetStartStop();

        project_buffer.ResetLoops();
        clip_buffers[sc].ResetLoops();

        vol[enginetype]=75;
        pan[enginetype]=0;
    }

    // Amp section
    if ((phy_ctrl[16].value!=0) && !(ampA>=100 && phy_ctrl[16].value==1) && !(ampA<=0+1 && phy_ctrl[16].value==-1))    {ampA+=phy_ctrl[16].value ; env.SetTime(ADENV_SEG_ATTACK,ampA/100.0f);}
    if ((phy_ctrl[17].value!=0) && !(ampD>=100 && phy_ctrl[17].value==1) && !(ampD<=0+1 && phy_ctrl[17].value==-1)) {ampD+=phy_ctrl[17].value ; env.SetTime(ADENV_SEG_DECAY,ampD/100.0f);}
    if ((phy_ctrl[18].value!=0) && !(ampS>=100 && phy_ctrl[18].value==1) && !(ampS<=0+1 && phy_ctrl[18].value==-1)) {ampS+=phy_ctrl[18].value; }
    if ((phy_ctrl[19].value!=0) && !(ampR>=100 && phy_ctrl[19].value==1) && !(ampR<=0+1 && phy_ctrl[19].value==-1)) {ampR+=phy_ctrl[19].value ; }

    if (phy_ctrl[60].value && phy_ctrl[74].value){ // suppr + magicamp => reset everything in amp section
        ampA=10;
        ampD=30;
        ampS=50;
        ampR=30;
        
        env.SetTime(ADENV_SEG_ATTACK,ampA/100.0f);
        env.SetTime(ADENV_SEG_DECAY,ampD/100.0f);
    }

    // Filter for clip
    if (phy_ctrl[76].value) {
        if (now-last_time_filtertype_clip>encoder_filter_latency){
            if (filtertype==4) {filtertype=0;}
            else {filtertype+=1;}
            last_time_filtertype_clip = System::GetNow();
        }
    }

    if ((phy_ctrl[9].value!=0) && !(filterA>=100-1 && phy_ctrl[9].value==1) && !(filterA<=0+1 && phy_ctrl[9].value==-1))    {filterA+=2*phy_ctrl[9].value ; filterADSR.SetAttackTime(10.0f*filterA/100.0f);}
    if ((phy_ctrl[10].value!=0) && !(filterD>=100-1 && phy_ctrl[10].value==1) && !(filterD<=0+1 && phy_ctrl[10].value==-1)) {filterD+=2*phy_ctrl[10].value ; filterADSR.SetDecayTime(10.0f*filterD/100.0f);}
    if ((phy_ctrl[11].value!=0) && !(filterS>=100-1 && phy_ctrl[11].value==1) && !(filterS<=0+1 && phy_ctrl[11].value==-1)) {filterS+=2*phy_ctrl[11].value; filterADSR.SetSustainLevel(10.0f*filterS/100.0f);}
    if ((phy_ctrl[12].value!=0) && !(filterR>=100-1 && phy_ctrl[12].value==1) && !(filterR<=0+1 && phy_ctrl[12].value==-1)) {filterR+=2*phy_ctrl[12].value ; filterADSR.SetReleaseTime(10.0f*filterR/100.0f);}

    // filter cutoff
    if ((phy_ctrl[6].value!=0) && (!(filtercutoff>=100-1 && phy_ctrl[6].value==1) && !(filtercutoff<=0+1 && phy_ctrl[6].value==-1))) {filtercutoff+=2*phy_ctrl[6].value ; filter.SetFreq(0.1f*pow(200000.0f,filtercutoff/100.0f));}
    // filter Res
    if ((phy_ctrl[7].value!=0) && !(filterres>=100.0f-1.0f && phy_ctrl[7].value==1) && !(filterres<=0.0f+1.0f && phy_ctrl[7].value==-1)) {filterres+=2*phy_ctrl[7].value ; filter.SetRes(filterres/100.0f);}


    if (phy_ctrl[60].value && phy_ctrl[72].value){ // suppr + magicfilter => reset everything in filter section
        filtercutoff=100;
        filtertype=LOW;
        filterres=0;
        filterenvamount=0;
        filterA=10;
        filterD=80;
        filterS=50;
        filterR=30;

        filter.SetFreq(0.1f*pow(200000.0f,filtercutoff/100.0f));
        filter.SetRes(filterres/100.0f);
        filterADSR.SetAttackTime(10.0f*filterA/100.0f);
        filterADSR.SetDecayTime(10.0f*filterD/100.0f);
        filterADSR.SetSustainLevel(10.0f*filterS/100.0f);
        filterADSR.SetReleaseTime(10.0f*filterR/100.0f);
    }

    // Effects for clip
    for (int i=0;i<8;i++){
        if (phy_ctrl[61+i].value && now-last_time_sfx[i]>latency && !phy_ctrl[60].value) { // and not suppr because combo used to reinit sfx params
            if (sfx_state[i]==true) sfx_state[i]=false;
            else                   {sfx_state[i]=true;}
            last_time_sfx[i]=System::GetNow();
        }
    }

    if (sfx_state[COMP] && last_sfx_pressed==COMP){
        if ((phy_ctrl[20].value!=0) &&!(compthreshold==0 && phy_ctrl[20].value==1) && !(compthreshold==-80 && phy_ctrl[20].value==-1)) {compthreshold+=phy_ctrl[20].value ; comp.SetThreshold(compthreshold);}
        if ((phy_ctrl[21].value!=0) &&!(compratio==40 && phy_ctrl[21].value==1) && !(compratio<=1 && phy_ctrl[21].value==-1)) {compratio+=phy_ctrl[21].value ; comp.SetRatio(compratio);}
        if ((phy_ctrl[22].value!=0) && !(compattack==10000 && phy_ctrl[22].value==1) && !(compattack<=1 && phy_ctrl[22].value==-1)) {compattack+=phy_ctrl[22].value; comp.SetAttack(compattack/1000.0f);}
        if ((phy_ctrl[23].value!=0) && !(comprelease==10000 && phy_ctrl[23].value==1) && !(comprelease<=1 && phy_ctrl[23].value==-1)) {comprelease+=phy_ctrl[23].value; comp.SetRelease(comprelease/1000.0f);}
    }
    if (phy_ctrl[61].value && phy_ctrl[60].value){compthreshold=0; compratio=0; compattack=0; comprelease=0; comp.SetThreshold(compthreshold); comp.SetRatio(compratio); comp.SetAttack(compattack/1000.0f); comp.SetRelease(comprelease/1000.0f);} // suppr button - reinit params

    if (sfx_state[OVERD] && last_sfx_pressed==OVERD){
        if ((phy_ctrl[20].value!=0) && !(drive==100 && phy_ctrl[20].value==1) && !(drive==0 && phy_ctrl[20].value==-1)) {drive+=phy_ctrl[20].value ; over.SetDrive(drive/100.0f);}
            //
            //
            //
    }
    if (phy_ctrl[62].value && phy_ctrl[60].value){drive=0; over.SetDrive(drive/100.0f);} // suppr button - reinit params
    
    if (sfx_state[PHASER] && last_sfx_pressed==PHASER){
        if ((phy_ctrl[20].value!=0) &&!(phaserpoles==8 && phy_ctrl[20].value==1) && !(phaserpoles==1 && phy_ctrl[20].value==-1)) {phaserpoles+=phy_ctrl[20].value ; phas.SetPoles(phaserpoles);}
        if ((phy_ctrl[21].value!=0) &&!(phaserlfofreq==100 && phy_ctrl[21].value==1) && !(phaserlfofreq==0 && phy_ctrl[21].value==-1)) {phaserlfofreq+=phy_ctrl[21].value ; phas.SetLfoFreq(0.1f*pow(200000.0f,phaserlfofreq/100.0f));}
        if ((phy_ctrl[22].value!=0) && !(phaserfreq==100 && phy_ctrl[22].value==1) && !(phaserfreq==0 && phy_ctrl[22].value==-1)) {phaserfreq+=phy_ctrl[22].value; phas.SetFreq(0.1f*pow(200000.0f,phaserfreq/100.0f));}
        if ((phy_ctrl[23].value!=0) && !(phaserfeedback==100 && phy_ctrl[23].value==1) && !(phaserfeedback==0 && phy_ctrl[23].value==-1)) {phaserfeedback+=phy_ctrl[23].value; phas.SetFeedback(phaserfeedback/100.0f);}
    }
    if (phy_ctrl[63].value && phy_ctrl[60].value){phaserpoles=1; phaserlfofreq=0; phaserfreq=0; phaserfeedback=0; phas.SetPoles(phaserpoles); phas.SetLfoFreq(0.1f*pow(200000.0f,phaserlfofreq/100.0f)); phas.SetFreq(0.1f*pow(200000.0f,phaserfreq/100.0f)); phas.SetFeedback(phaserfeedback/100.0f);} // suppr button - reinit params

    if (sfx_state[CHORUS] && last_sfx_pressed==CHORUS){
        if ((phy_ctrl[20].value!=0) && !(chorusdelay==100 && phy_ctrl[20].value==1) && !(chorusdelay==0 && phy_ctrl[20].value==-1)) {chorusdelay+=phy_ctrl[20].value ; chor.SetDelay(chorusdelay/100.0f);}
        if ((phy_ctrl[21].value!=0) && !(choruslfofreq==100 && phy_ctrl[21].value==1) && !(choruslfofreq==0 && phy_ctrl[21].value==-1)) {choruslfofreq+=phy_ctrl[21].value ; chor.SetLfoFreq(0.1f*pow(200000.0f,choruslfofreq/100.0f));}
        if ((phy_ctrl[22].value!=0) && !(choruslfodepth==100 && phy_ctrl[22].value==1) && !(choruslfodepth==0 && phy_ctrl[22].value==-1)) {choruslfodepth+=phy_ctrl[22].value; chor.SetLfoDepth(choruslfodepth/100.0f);}
        if ((phy_ctrl[23].value!=0) && !(chorusfeedbacklr==100 && phy_ctrl[23].value==1) && !(chorusfeedbacklr==0 && phy_ctrl[23].value==-1)) {chorusfeedbacklr+=phy_ctrl[23].value; chor.SetFeedback(chorusfeedbacklr/100.0f,chorusfeedbacklr/100.0f);}
    }
    if (phy_ctrl[64].value && phy_ctrl[60].value){chorusdelay=0; choruslfofreq=0; choruslfodepth=0; chorusfeedbacklr=0; chor.SetDelay(chorusdelay/100.0f); chor.SetLfoFreq(0.1f*pow(200000.0f,choruslfofreq/100.0f)); chor.SetLfoDepth(choruslfodepth/100.0f); chor.SetFeedback(chorusfeedbacklr/100.0f,chorusfeedbacklr/100.0f);} // suppr button - reinit params

   if (sfx_state[RED] && last_sfx_pressed==RED){
        if ((phy_ctrl[20].value!=0) && !(redbitdepth==100 && phy_ctrl[20].value==1) && !(redbitdepth==0 && phy_ctrl[20].value==-1)) {redbitdepth+=phy_ctrl[20].value ; red.SetBitDepth(redbitdepth/100.0f*16);}
        if ((phy_ctrl[21].value!=0) && !(redcrushrate==100 && phy_ctrl[21].value==1) && !(redcrushrate==0 && phy_ctrl[21].value==-1)) {redcrushrate+=phy_ctrl[21].value ; red.SetCrushRate(pow(SAMPLE_RATE,redcrushrate/100.0f));}
        //
        if ((phy_ctrl[23].value!=0) && !(redamount==100 && phy_ctrl[22].value==1) && !(redamount==0 && phy_ctrl[23].value==-1)) {redamount+=phy_ctrl[23].value;}
    }
    if (phy_ctrl[65].value && phy_ctrl[60].value){redbitdepth=0; redcrushrate=100; redamount=50; red.SetBitDepth(redbitdepth/100.0f*16); red.SetCrushRate(pow(SAMPLE_RATE,redcrushrate/100.0f));} // suppr button - reinit params

    if (sfx_state[RESO] && last_sfx_pressed==RESO){
        if ((phy_ctrl[20].value!=0) &&!(resbrightness==100 && phy_ctrl[20].value==1) && !(resbrightness==0 && phy_ctrl[20].value==-1)) {resbrightness+=phy_ctrl[20].value ; res.SetBrightness(resbrightness/100.0f);}
        if ((phy_ctrl[21].value!=0) &&!(resdamping==100 && phy_ctrl[21].value==1) && !(resdamping==0 && phy_ctrl[21].value==-1)) {resdamping+=phy_ctrl[21].value ; res.SetDamping(resdamping/100.0f);}
        if ((phy_ctrl[22].value!=0) && !(resfreq==100 && phy_ctrl[22].value==1) && !(resfreq==0 && phy_ctrl[22].value==-1)) {resfreq+=phy_ctrl[22].value; res.SetFreq(0.1f*pow(200000.0f,resfreq/100.0f));}
        if ((phy_ctrl[23].value!=0) && !(resstructure==100 && phy_ctrl[23].value==1) && !(resstructure==0 && phy_ctrl[23].value==-1)) {resstructure+=phy_ctrl[23].value; res.SetStructure(resstructure/100.0f);}
    }
        if (!sfx_state[RESO]){res.Init(0,10,SAMPLE_RATE);} // clear reso buffer when effect turned off
    if (phy_ctrl[66].value && phy_ctrl[60].value){resbrightness=0; resdamping=0; resfreq=50; resstructure=0; res.SetBrightness(resbrightness/100.0f); res.SetDamping(resdamping/100.0f); res.SetFreq(0.1f*pow(200000.0f,resfreq/100.0f)); res.SetStructure(resstructure/100.0f);} // suppr button - reinit paramsb

    
    if (sfx_state[DELAY] && last_sfx_pressed==DELAY){
        if ((phy_ctrl[20].value!=0) && !(delaytimel==100 && phy_ctrl[20].value==1) && !(delaytimel==0 && phy_ctrl[20].value==-1)) {delaytimel+=phy_ctrl[20].value; delay[0].delayTarget = delaytimel/100.0f * (DELAY_MAX - .05*SAMPLE_RATE) + .05*SAMPLE_RATE;}
        if ((phy_ctrl[21].value!=0) && !(delaytimer==100 && phy_ctrl[21].value==1) && !(delaytimer==0 && phy_ctrl[21].value==-1)) {delaytimer+=phy_ctrl[21].value; delay[1].delayTarget = delaytimer/100.0f * (DELAY_MAX - .05*SAMPLE_RATE) + .05*SAMPLE_RATE;}
        if ((phy_ctrl[22].value!=0) && !(delayfeedback==100 && phy_ctrl[22].value==1) && !(delayfeedback==0 && phy_ctrl[22].value==-1)) {delayfeedback+=phy_ctrl[22].value;}
        if ((phy_ctrl[23].value!=0) && !(delayamount==100 && phy_ctrl[23].value==1) && !(delayamount==0 && phy_ctrl[23].value==-1)) {delayamount+=phy_ctrl[23].value;}
        
    }
    if (!sfx_state[DELAY]){
        delMems[0].Init();
        delMems[1].Init();
        delay[0].del=&delMems[0];
        delay[1].del=&delMems[1];
    } // clear del buffer when effect turned off
    if (phy_ctrl[67].value && phy_ctrl[60].value){delaytimel=80; delaytimer=80; delayfeedback=40; delayamount=50;} // suppr button - reinit params
    
    if (sfx_state[REV] && last_sfx_pressed==REV){
        //if ((phy_ctrl[20].value!=0) && !(revfeedback==100 && phy_ctrl[20].value==1) && !(revfeedback==0 && phy_ctrl[20].value==-1)) {revfeedback+=phy_ctrl[20].value ; rev.SetFeedback(revfeedback/100.0f);}
        if ((phy_ctrl[21].value!=0) && !(revlpfreq==100 && phy_ctrl[21].value==1) && !(revlpfreq==0 && phy_ctrl[21].value==-1)) {revlpfreq+=phy_ctrl[21].value ; rev.SetLpFreq(pow(20000.0f,revlpfreq/100.0f));}
        // 
        if ((phy_ctrl[23].value!=0) && !(revamount==100 && phy_ctrl[23].value==1) && !(revamount==0 && phy_ctrl[23].value==-1)) {revamount+=phy_ctrl[23].value;}
    }
    if (!sfx_state[REV]){rev.Init(SAMPLE_RATE);} // clear rev buffer when effect turned off
    if (phy_ctrl[68].value && phy_ctrl[60].value){/*revfeedback=97;*/ revlpfreq=93; revamount=20; /*rev.SetFeedback(revfeedback/100.0f);*/ rev.SetLpFreq(pow(20000.0f,revlpfreq/100.0f));} // suppr button - reinit paramsb

    if (phy_ctrl[60].value && phy_ctrl[75].value){ // suppr + magicfx => reset everything in fx section
        compthreshold=0; compratio=0; compattack=0; comprelease=0; comp.SetThreshold(compthreshold); comp.SetRatio(compratio); comp.SetAttack(compattack/1000.0f); comp.SetRelease(comprelease/1000.0f);
        drive=0; over.SetDrive(drive/100.0f);
        phaserpoles=1; phaserlfofreq=0; phaserfreq=0; phaserfeedback=0; phas.SetPoles(phaserpoles); phas.SetLfoFreq(0.1f*pow(200000.0f,phaserlfofreq/100.0f)); phas.SetFreq(0.1f*pow(200000.0f,phaserfreq/100.0f)); phas.SetFeedback(phaserfeedback/100.0f);
        chorusdelay=0; choruslfofreq=0; choruslfodepth=0; chorusfeedbacklr=0; chor.SetDelay(chorusdelay/100.0f); chor.SetLfoFreq(0.1f*pow(200000.0f,choruslfofreq/100.0f)); chor.SetLfoDepth(choruslfodepth/100.0f); chor.SetFeedback(chorusfeedbacklr/100.0f,chorusfeedbacklr/100.0f);
        redbitdepth=0; redcrushrate=100; redamount=50; red.SetBitDepth(redbitdepth/100.0f*16); red.SetCrushRate(pow(SAMPLE_RATE,redcrushrate/100.0f));
        resbrightness=0; resdamping=0; resfreq=50; resstructure=0; res.SetBrightness(resbrightness/100.0f); res.SetDamping(resdamping/100.0f); res.SetFreq(0.1f*pow(200000.0f,resfreq/100.0f)); res.SetStructure(resstructure/100.0f);
        delaytimel=80; delaytimer=80; delayfeedback=40; delayamount=50;
        /*revfeedback=97;*/ revlpfreq=93; revamount=20; /*rev.SetFeedback(revfeedback/100.0f);*/ rev.SetLpFreq(pow(20000.0f,revlpfreq/100.0f));
        
        for (int i=0;i<8;i++){
            sfx_state[i]=0;
        }
    }

    // Lfo rate
    if ((phy_ctrl[13].value!=0) && !(lforate>=100-1 && phy_ctrl[13].value==1) && !(lforate<=1 && phy_ctrl[13].value==-1)) {lforate+=2*phy_ctrl[13].value ; lfo.SetFreq(0.1f*pow(200000.0f,lforate/100.0f));}
    // lfo Type
    if (phy_ctrl[14].value!=0){
        if (phy_ctrl[14].value){
            if (lfotype==4){lfotype=0;}
            else {lfotype+=1;}
        }
        else {
            if (lfotype<=-1) {lfotype=4;}
            else {lfotype-=1;}
        }
        lfo.SetWaveform(waveforms[lfotype]);
    }
    // lfo Amount
    if ((phy_ctrl[15].value!=0) && !(lfoamount>=100-1 && phy_ctrl[15].value==1) && !(lfoamount<=1 && phy_ctrl[15].value==-1)) {lfoamount+=2*phy_ctrl[15].value ; lfo.SetAmp(lfoamount/100.0f);}

    // lfo target
    if (phy_ctrl[59].value){ // lfo
        if (phy_ctrl[60].value){ // suppr button
            for (int i=0;i<10;i++){lfo_targets[i]=0;} // reset all targets
        }
        else {
            int k = in_lfo_targets_list(0);
            
            // vol pan mod for each clip
            bool letter_volpan_mod=false; // to unable global vol or pan mod in else ifs below
            int a = 0;
            int b = 0;
            for (int l=0; l<26;l++){
                a = in_lfo_targets_list(l+1);
                b = in_lfo_targets_list(l+1+26);
                if (phy_ctrl[33+l].value && !phy_ctrl[5].value && k<10){ // and k<10 so list not full
                    sc=l;
                    letter_volpan_mod=true; // even if doesn't succeed, letter was pressed so no vol pan global
                    if (!phy_ctrl[78].value && a==10){ // vol mode
                        if (phy_ctrl[5].value==1){lfo_targets[k]=l+1;}
                        else if (phy_ctrl[5].value==-1){for (int i=a;i<10;i++){lfo_targets[i]=lfo_targets[i+1];}lfo_targets[9]=0;}
                    }
                    if (phy_ctrl[78].value && b==10){ // pan mode
                        if (phy_ctrl[5].value==1){lfo_targets[k]=l+1+26;}
                        else if (phy_ctrl[5].value==-1){for (int i=b;i<10;i++){lfo_targets[i]=lfo_targets[i+1];}lfo_targets[9]=0;}
                    }
                }
            }

            // general lfo targets
            if (phy_ctrl[2].value!=0){ // pitch
                a = in_lfo_targets_list(PITCH);
                if (phy_ctrl[2].value==1 && a==10 && k<10){lfo_targets[k]=PITCH;}
                else if (phy_ctrl[2].value==-1 && a<10){for (int i=a;i<10;i++){lfo_targets[i]=lfo_targets[i+1];}lfo_targets[9]=0;}
            }
            else if (phy_ctrl[3].value!=0){ // waveform
                a = in_lfo_targets_list(WAVEFORM);
                if (phy_ctrl[3].value==1 && a==10 && k<10){lfo_targets[k]=WAVEFORM;}
                else if (phy_ctrl[3].value==-1 && a<10){for (int i=a;i<10;i++){lfo_targets[i]=lfo_targets[i+1];}lfo_targets[9]=0;}
            }
            else if (phy_ctrl[4].value!=0 && !phy_ctrl[77].value){ // start
                a = in_lfo_targets_list(START);
                if (phy_ctrl[4].value==1 && a==10 && k<10){lfo_targets[k]=START;}
                else if (phy_ctrl[4].value==-1 && a<10){for (int i=a;i<10;i++){lfo_targets[i]=lfo_targets[i+1];}lfo_targets[9]=0;}
            }
            else if (phy_ctrl[4].value!=0 && phy_ctrl[77].value){ // stop
                a = in_lfo_targets_list(STOP);
                if (phy_ctrl[4].value==1 && a==10 && k<10){lfo_targets[k]=STOP;}
                else if (phy_ctrl[4].value==-1 && a<10){for (int i=a;i<10;i++){lfo_targets[i]=lfo_targets[i+1];}lfo_targets[9]=0;}
            }
            else if (phy_ctrl[5].value!=0 && !phy_ctrl[78].value && !letter_volpan_mod){ // vol
                a = in_lfo_targets_list(VOL);
                if (phy_ctrl[5].value==1 && a==10 && k<10){lfo_targets[k]=VOL;}
                else if (phy_ctrl[5].value==-1 && a<10){for (int i=a;i<10;i++){lfo_targets[i]=lfo_targets[i+1];}lfo_targets[9]=0;}
            }
            else if (phy_ctrl[5].value!=0 && phy_ctrl[78].value && !letter_volpan_mod){ // pan
                a = in_lfo_targets_list(PAN);
                if (phy_ctrl[5].value==1 && a==10 && k<10){lfo_targets[k]=PAN;}
                else if (phy_ctrl[5].value==-1 && a<10){for (int i=a;i<10;i++){lfo_targets[i]=lfo_targets[i+1];}lfo_targets[9]=0;}
            }
            else if (phy_ctrl[6].value!=0){ // cutoff
                a = in_lfo_targets_list(FILTERCUTOFF);
                if (phy_ctrl[6].value==1 && a==10 && k<10){lfo_targets[k]=FILTERCUTOFF;}
                else if (phy_ctrl[6].value==-1 && a<10){for (int i=a;i<10;i++){lfo_targets[i]=lfo_targets[i+1];}lfo_targets[9]=0;}
            }
            else if (phy_ctrl[7].value!=0){ // res
                a = in_lfo_targets_list(FILTERRESONANCE);
                if (phy_ctrl[7].value==1 && a==10 && k<10){lfo_targets[k]=FILTERRESONANCE;}
                else if (phy_ctrl[7].value==-1 && a<10){for (int i=a;i<10;i++){lfo_targets[i]=lfo_targets[i+1];}lfo_targets[9]=0;}
            }
            else if (phy_ctrl[8].value!=0){ // envamount
                a = in_lfo_targets_list(FILTERENVAMOUNT);
                if (phy_ctrl[8].value==1 && a==10 && k<10){lfo_targets[k]=FILTERENVAMOUNT;}
                else if (phy_ctrl[8].value==-1 && a<10){for (int i=a;i<10;i++){lfo_targets[i]=lfo_targets[i+1];}lfo_targets[9]=0;}
            }
            else if (phy_ctrl[9].value!=0){ // filter A
                a = in_lfo_targets_list(FILTERA);
                if (phy_ctrl[9].value==1 && a==10 && k<10){lfo_targets[k]=FILTERA;}
                else if (phy_ctrl[9].value==-1 && a<10){for (int i=a;i<10;i++){lfo_targets[i]=lfo_targets[i+1];}lfo_targets[9]=0;}
            }
            else if (phy_ctrl[10].value!=0){ // filter D
                a = in_lfo_targets_list(FILTERD);
                if (phy_ctrl[10].value==1 && a==10 && k<10){lfo_targets[k]=FILTERD;}
                else if (phy_ctrl[10].value==-1 && a<10){for (int i=a;i<10;i++){lfo_targets[i]=lfo_targets[i+1];}lfo_targets[9]=0;}
            }
            else if (phy_ctrl[11].value!=0){ // filter S
                a = in_lfo_targets_list(FILTERS);
                if (phy_ctrl[11].value==1 && a==10 && k<10){lfo_targets[k]=FILTERS;}
                else if (phy_ctrl[11].value==-1 && a<10){for (int i=a;i<10;i++){lfo_targets[i]=lfo_targets[i+1];}lfo_targets[9]=0;}
            }
            else if (phy_ctrl[12].value!=0){ // filter R
                a = in_lfo_targets_list(FILTERR);
                if (phy_ctrl[12].value==1 && a==10 && k<10){lfo_targets[k]=FILTERR;}
                else if (phy_ctrl[12].value==-1 && a<10){for (int i=a;i<10;i++){lfo_targets[i]=lfo_targets[i+1];}lfo_targets[9]=0;}
            }
            else if (phy_ctrl[13].value!=0){ // lfo rate
                a = in_lfo_targets_list(LFORATE);
                if (phy_ctrl[13].value==1 && a==10 && k<10){lfo_targets[k]=LFORATE;}
                else if (phy_ctrl[13].value==-1 && a<10){for (int i=a;i<10;i++){lfo_targets[i]=lfo_targets[i+1];}lfo_targets[9]=0;}
            }
            else if (phy_ctrl[14].value!=0){ // lfo type
                a = in_lfo_targets_list(LFOTYPE);
                if (phy_ctrl[14].value==1 && a==10 && k<10){lfo_targets[k]=LFOTYPE;}
                else if (phy_ctrl[14].value==-1 && a<10){for (int i=a;i<10;i++){lfo_targets[i]=lfo_targets[i+1];}lfo_targets[9]=0;}
            }
            else if (phy_ctrl[15].value!=0){ // lfo amount
                a = in_lfo_targets_list(LFOAMOUNT);
                if (phy_ctrl[15].value==1 && a==10 && k<10){lfo_targets[k]=LFOAMOUNT;}
                else if (phy_ctrl[15].value==-1 && a<10){for (int i=a;i<10;i++){lfo_targets[i]=lfo_targets[i+1];}lfo_targets[9]=0;}
            }
            else if (phy_ctrl[16].value!=0){ // amp A
                a = in_lfo_targets_list(AMPA);
                if (phy_ctrl[16].value==1 && a==10 && k<10){lfo_targets[k]=AMPA;}
                else if (phy_ctrl[16].value==-1 && a<10){for (int i=a;i<10;i++){lfo_targets[i]=lfo_targets[i+1];}lfo_targets[9]=0;}
            }
            else if (phy_ctrl[17].value!=0){ // amp D
                a = in_lfo_targets_list(AMPD);
                if (phy_ctrl[17].value==1 && a==10 && k<10){lfo_targets[k]=AMPD;}
                else if (phy_ctrl[17].value==-1 && a<10){for (int i=a;i<10;i++){lfo_targets[i]=lfo_targets[i+1];}lfo_targets[9]=0;}
            }
            else if (phy_ctrl[18].value!=0){ // amp S
                a = in_lfo_targets_list(AMPS);
                if (phy_ctrl[18].value==1 && a==10 && k<10){lfo_targets[k]=AMPS;}
                else if (phy_ctrl[18].value==-1 && a<10){for (int i=a;i<10;i++){lfo_targets[i]=lfo_targets[i+1];}lfo_targets[9]=0;}
            }
            else if (phy_ctrl[19].value!=0){ // amp R
                a = in_lfo_targets_list(AMPR);
                if (phy_ctrl[19].value==1 && a==10 && k<10){lfo_targets[k]=AMPR;}
                else if (phy_ctrl[19].value==-1 && a<10){for (int i=a;i<10;i++){lfo_targets[i]=lfo_targets[i+1];}lfo_targets[9]=0;}
            }
            else if (phy_ctrl[20].value!=0){ // fx1
                a = in_lfo_targets_list(FX1);
                if (phy_ctrl[20].value==1 && a==10 && k<10){lfo_targets[k]=FX1;}
                else if (phy_ctrl[20].value==-1 && a<10){for (int i=a;i<10;i++){lfo_targets[i]=lfo_targets[i+1];}lfo_targets[9]=0;}
            }
            else if (phy_ctrl[21].value!=0){ // fx2
                a = in_lfo_targets_list(FX2);
                if (phy_ctrl[21].value==1 && a==10 && k<10){lfo_targets[k]=FX2;}
                else if (phy_ctrl[21].value==-1 && a<10){for (int i=a;i<10;i++){lfo_targets[i]=lfo_targets[i+1];}lfo_targets[9]=0;}
            }
            else if (phy_ctrl[22].value!=0){ // fx3
                a = in_lfo_targets_list(FX3);
                if (phy_ctrl[22].value==1 && a==10 && k<10){lfo_targets[k]=FX3;}
                else if (phy_ctrl[22].value==-1 && a<10){for (int i=a;i<10;i++){lfo_targets[i]=lfo_targets[i+1];}lfo_targets[9]=0;}
            }
            else if (phy_ctrl[23].value!=0){ // fx4
                a = in_lfo_targets_list(FX4);
                if (phy_ctrl[23].value==1 && a==10 && k<10){lfo_targets[k]=FX4;}
                else if (phy_ctrl[23].value==-1 && a<10){for (int i=a;i<10;i++){lfo_targets[i]=lfo_targets[i+1];}lfo_targets[9]=0;}
            }
        }
    }


    if (phy_ctrl[60].value && phy_ctrl[73].value){ // suppr + magiclfo => reset everything in lfo section
        lforate=0;
        lfotype=0;
        lfoamount=0;
        lfo.SetWaveform(waveforms[lfotype]);
        lfo.SetFreq(0.1f*pow(200000.0f,lforate/100.0f));
        lfo.SetAmp(lfoamount/100.0f);

        for (int i=0;i<10;i++){
            lfo_targets[i]=0;
        }
    }


    // project mode

    if (phy_ctrl[31].value){ // loop button - checking loop first then project (special)
        if (phy_ctrl[24].value){ // projectbutton
            if (now-last_time_loop_project>latency){
                if (now-last_time_loop_released_project>infloop_latency && not_released_for_inf_loop_project){
                    project_buffer.ResetLoops();
                    project_buffer.AdVitamAeternamLoops();
                }
                else {
                    project_buffer.AddLoops(1);
                }
                last_time_loop_project =System::GetNow();
                not_released_for_inf_loop_project=true;
            }
        }
        else {
            not_released_for_inf_loop_project=false;
            last_time_loop_released_project =System::GetNow();
        }
    }
    else {
        not_released_for_inf_loop_project=false;
    }

    if (phy_ctrl[25].value && phy_ctrl[26].value){ // play + stop + project
        if (phy_ctrl[24].value){ // projectbutton  | play prjt as long as play + stop + prjt are pressed
            if (!project_buffer.IsPlaying()){project_buffer.Play();}
        }
        else {
            project_buffer.Play(false);
        }
    }

    if (phy_ctrl[24].value){ // projectbutton (previously project mode as well)
        /*
        for (int l=0;l++;l<26){ // load project from sd card to daisy
            if (phy_ctrl[33+l].value){
                std::string result;
                const char* cstr;
                for (int k=0;k++;k<26){
                    save_file_to_sd(sp,k); // Save previously selected project
                    load_file_from_sd(l,k); // then load newly selected project
                }
                sp=l; // after saving old project
            }
        }
        */

        // vol pan
        if (phy_ctrl[5].value==1){ // volpan knob increase
            if (phy_ctrl[78].value){ // pan mode
                if (projectpan<50){projectpan+=5;}
            }
            else{ // vol mode
                if (projectvol<150){projectvol+=5;}
            }
        }
        else if (phy_ctrl[5].value==-1){ // volpan knob decrease
            if (phy_ctrl[78].value){ // pan mode
                if (projectpan>-50){projectpan-=5;}
            }
            else{ // vol mode
                if (projectvol>0){projectvol-=5;}
            }
        }


        // startstopclic & startstopknob
        if (phy_ctrl[4].value!=0){ // startstopknob
            if (now-last_time_startstop_project>encoder_selector_latency){
                if (phy_ctrl[77].value){ // start mode
                    project_buffer.Trim((phy_ctrl[4].value == 1) ? 2 : 1,0);
                }
                else if (!phy_ctrl[77].value && !phy_ctrl[60].value){ // stop mode (and not suppr, to prevent from moving knob by pressing it while re init start stop values)
                    project_buffer.Trim(0,(phy_ctrl[4].value == 1) ? 2 : 1);
                }
                last_time_startstop_project =System::GetNow();
            }
        }
        if (phy_ctrl[60].value && phy_ctrl[77].value){ // suppr button & starstopclick to re init start and stop values
            if (now-last_time_reinit_startstop_project>latency){
                project_buffer.ResetStartStop();
                last_time_reinit_startstop_project = System::GetNow();
            }
        }

        if (phy_ctrl[60].value){ // suppr + project to clear it out
                project_buffer.Clear();
            }
        
        if (phy_ctrl[25].value && !phy_ctrl[30].value){ // Play button && not sampler - bcs will play direct as well...
            if (now-last_time_play_project>latency){
                project_buffer.Record(false);
                project_buffer.Play(false);
                project_buffer.Play();
                last_time_play_project = System::GetNow();
            }
        }

        if (phy_ctrl[26].value && !phy_ctrl[77].value && !phy_ctrl[25].value && !phy_ctrl[30].value){ // Stop button and not startstopclick (used to re init start stop values) and not sampler
            project_buffer.Play(false);
        }

        if (phy_ctrl[27].value){ // Rec button
            if (now-last_time_rec_project>latency){
                if (project_buffer.IsRecording()){
                    project_buffer.Record(false);
                }
                else if (!project_buffer.IsRecording()){
                    project_buffer.Play(false);
                    project_buffer.Record();
                }
                last_time_rec_project = System::GetNow();
            }
        }
    }
    else{ // clip mode
        for (int l=0; l<26;l++){
            
            // vol pan
            if (phy_ctrl[5].value==1){ // volpan knob increase
                if (phy_ctrl[33+l].value){ // letter
                    sc=l;
                    if (phy_ctrl[78].value){ // pan mode
                        if (clips[l].pan<50){clips[l].pan+=5;}
                    }
                    else{ // vol mode
                        if (clips[l].vol<150){clips[l].vol+=5;}
                    }
                }
            }
            else if (phy_ctrl[5].value==-1){ // volpan knob decrease
                if (phy_ctrl[33+l].value){ // letter
                    sc=l;
                    if (phy_ctrl[78].value){ // pan mode
                        if (clips[l].pan>-50){clips[l].pan-=5;}
                    }
                    else{ // vol mode
                        if (clips[l].vol>0){clips[l].vol-=5;}
                    }
                }
            }

            // startstopclic & startstopknob
            if (phy_ctrl[4].value!=0){ // startstopknob
                if (phy_ctrl[33+l].value){
                    sc=l;
                    if (now-last_time_startstop_clip>encoder_selector_latency){
                        if (phy_ctrl[77].value){ // start mode
                            clip_buffers[l].Trim((phy_ctrl[4].value == 1) ? 2 : 1,0);
                        }
                        else if (!phy_ctrl[77].value && !phy_ctrl[60].value){ // stop mode (and not suppr, to prevent from moving knob by pressing it while re init start stop values)
                            clip_buffers[l].Trim(0,(phy_ctrl[4].value == 1) ? 2 : 1);
                        }
                        last_time_startstop_clip =System::GetNow();
                    }
                }
            }
            if (phy_ctrl[60].value && phy_ctrl[77].value && phy_ctrl[33+l].value){ // suppr button & starstopclick & letter to re init start and stop values
                sc=l;
                if (now-last_time_reinit_startstop_clip>latency){
                    clip_buffers[l].ResetStartStop();
                    last_time_reinit_startstop_clip = System::GetNow();
                }
            }

            if (phy_ctrl[60].value && phy_ctrl[33+l].value){ // suppr + letter to clear out clip
                sc=l;
                clip_buffers[l].Clear();
            }

            if (phy_ctrl[31].value){ // loop button
                if (phy_ctrl[33+l].value){
                    sc=l;
                    if (now-last_time_loop_clip>latency){
                        if (phy_ctrl[25].value){ // play button (looping for short clips) - not copied to project mode bcs they are supposed to be longer
                            clip_buffers[l].ResetLoops();
                            clip_buffers[l].Record(false);
                            if (!clip_buffers[l].IsPlaying()) {clip_buffers[l].Play();} // only if not playing, so if its playing dont restart the reading
                            clip_buffers[l].AdVitamAeternamLoops();
                        }

                        if (now-clips[l].last_time_loop_released_clip>infloop_latency && clips[l].not_released_for_inf_loop){
                            clip_buffers[l].ResetLoops();
                            clip_buffers[l].AdVitamAeternamLoops();
                        }
                        else if (!phy_ctrl[25].value) { // to be able to re init start and stop loop values 
                            clip_buffers[l].AddLoops(1);
                        }
                        last_time_loop_clip = System::GetNow();
                        clips[l].not_released_for_inf_loop=true;
                    }
                }
                else {
                    clips[l].not_released_for_inf_loop=false;
                    clips[l].last_time_loop_released_clip =System::GetNow();
                }
            }
            else {
                clips[l].not_released_for_inf_loop=false;
            }

            if (phy_ctrl[33+l].value){ // letter
                sc=l;
                if (phy_ctrl[25].value && !phy_ctrl[31].value && !phy_ctrl[26].value && !phy_ctrl[30].value){ // Play button and not loop button (so i can press both and loop short clips- cf. loop section) or not play (to play clips as long as i hold play + stop + clip) or not sampler (used to hear direct)
                    if (now-last_time_play_clip>latency){                       
                        clip_buffers[l].Record(false);
                        clip_buffers[l].Play(false);
                        clip_buffers[l].Play();
                        last_time_play_clip = System::GetNow();
                    }
                }
        
                if (phy_ctrl[26].value && !phy_ctrl[25].value && !phy_ctrl[30].value){ // Stop button and not play button and not sampler
                    clip_buffers[l].Play(false);
                }
        
                if (phy_ctrl[27].value){ // Rec button
                    if (now-last_time_rec_clip>latency){
                        if (clip_buffers[l].IsRecording()){
                            clip_buffers[l].Record(false);
                        }
                        else if (!clip_buffers[l].IsRecording()){//clips[l].status==NOT_PLAYING || clips[l].status==PLAYING_THE_RECORD){
                            for(int k=0;k<26;k++){ // stop recording for all other clips
                                clip_buffers[k].Record(false);
                            }                            
                            clip_buffers[l].Play(false);
                            clip_buffers[l].Record();
                        }
                        last_time_rec_clip = System::GetNow();
                    }
                }
            }
        }
    }
}

/*
void load_file_from_sd(int project, int clip)
{
    // Initialize the SDMMC interface and FatFS drivers
    SdmmcHandler::Config sd_cfg;
    sd_cfg.Defaults();
    sd.Init(sd_cfg);
    fsi.Init(FatFSInterface::Config::MEDIA_SD);

    if (f_mount(&fsi.GetSDFileSystem(), fsi.GetSDPath(), 1) != FR_OK)
    {
        // If some error is encountered in mounting the card, then simply return.
        return;
    }

    std::string result = "p" + std::to_string(project) + "c" + std::to_string(clip)+".wav";
    const char* filename = result.c_str();

    if (f_open(&file, filename, FA_OPEN_EXISTING | FA_READ) != FR_OK)
    {
        // If some error is encountered in opening the file, then simply return.
        f_close(&file);
        return;
    }

    UINT data_read;
    WAV_FormatTypeDef wav_header;

    // This will populate the wav_header struct with all the data we 
    // need to parse the wav file. Currently, the code doesn't actually use this header,
    // but you could write code that converts from the
    // several possible WAV storage types to int16_t or float for consistency.
    // It seems easier to simply ensure your WAV files are all in the same format, though.

    // You could also write this header along with the audio data if you'd like to
    // parse the wav file in your actual project.

    f_read(&file, &wav_header, sizeof(wav_header), &data_read);

    // This helps us keep track of the QSPI address to write to
    // between file data chunks. You can set its initial value to
    // whatever you want -- you'll just need to remember where that
    // is so your target application can load it from QSPI.
    uint32_t current_qspi_offset = 0;

    do
    {
        // This avoids attempted writes beyond the QSPI's address space
        if (current_qspi_offset >= QSPI_LEN)
            break;
        
        // The QSPI chip must be erased before any writes can be made,
        // and it can only be erased in certain sizes (4K, 32K, 64K, and full chip erase).
        // 64K is the fastest per byte without being too large, so that's what we'll use.
        if (current_qspi_offset % SECTOR_SIZE == 0)
        {
            hw.qspi.Erase(current_qspi_offset, current_qspi_offset + SECTOR_SIZE);
        }
        f_read(&file, sd_data_buffer, DATA_BUFFER_LEN, &data_read);

        hw.qspi.Write(current_qspi_offset, data_read, sd_data_buffer);
        clip_buffers[clip].WriteAmount(current_qspi_offset,data_read,sd_data_buffer);
        current_qspi_offset += data_read;
    } while (data_read == DATA_BUFFER_LEN);

    f_close(&file);
}
*/

int secure_lfo_with_mirrors(int signal, float lfo_out, int min, int max){ // mirror
    float lfo_ed_signal = signal + lfo_out;
    if (lfo_ed_signal>max){
        lfo_ed_signal=max-lfo_out;
    }
    else if (lfo_ed_signal<min){
        lfo_ed_signal=min+lfo_out;
    }
    // else (by default): just returns normal value
    return static_cast<int>(lfo_ed_signal);
}

float sfx_block(float input)//, int channel) // channel 0=L ; 1=R
{
    // Reverb
    if (!sfx_state[0] && !sfx_state[1] && !sfx_state[2] && !sfx_state[3] && !sfx_state[4] && !sfx_state[5] && !sfx_state[6] && !sfx_state[7]){return input;} // no effects
    else{
        // branch 1
        float branch_1=input;
        if (sfx_state[COMP]){branch_1=comp.Process(input);}
        if (sfx_state[OVERD]){branch_1=over.Process(input);}
        if (sfx_state[PHASER]){branch_1=phas.Process(input);}
        if (sfx_state[CHORUS]){branch_1=chor.Process(input);}

        // branch 2
        float branch_2=input;
        if (sfx_state[RED]){branch_2 = redamount/100.0f*red.Process(input)+branch_2*(1.0f-redamount/100.0f);}
        if (sfx_state[RESO]){branch_2=res.Process(input);}
        if (sfx_state[DELAY]){branch_2=(delay[0].Process(delayfeedback/100.0f,branch_2)+delay[1].Process(delayfeedback/100.0f,branch_2))/2.0f*(float)delayamount/100.0f+branch_2*(1.0f-delayamount/100.0f);}

        // trunk = branch 1 + branch 2
        float trunk = branch_1+branch_2/2.0f;
        float verbed_trunk;
        if (sfx_state[REV]){rev.Process(trunk,trunk,&verbed_trunk,&verbed_trunk);}
    
        return verbed_trunk*revamount/100.0f+trunk*(1.0f-revamount/100.0f);
    }
}

void AudioCallback(AudioHandle::InputBuffer  in,
                   AudioHandle::OutputBuffer out,
                   size_t                    size)
{
    float osc_out=0;
    float osc_outl=0;
    float osc_outr=0;
    float drums_outl=0;
    float drums_outr=0;
    float sampler_outl=0;
    float sampler_outr=0;

    float env_out;
    float filter_env;

    float filter_outl=0;
    float filter_outr=0;
    float lfo_out=0;
    
    for(size_t i = 0; i < size; i++)
    {
        out[0][i] = 0.f;   
        out[1][i] = 0.f;
        //out[2][i] = 0.f;
        //out[3][i] = 0.f;

        // LFO - Part of Commons
        for (int i=0;i<10;i++){
            if      (lfo_targets[i]==VOL){projectvol=secure_lfo_with_mirrors(projectvol,lfo_out,0,100);}
            else if (lfo_targets[i]==PAN){projectpan=secure_lfo_with_mirrors(projectpan,lfo_out,-50,50);}
            else if (lfo_targets[i]==FILTERCUTOFF){filter.SetFreq(0.1f*pow(200000.0f,(float)secure_lfo_with_mirrors(filtercutoff,lfo_out,0,100)/100.0f));}
            else if (lfo_targets[i]==FILTERRESONANCE){filter.SetRes((float)secure_lfo_with_mirrors(filterres,lfo_out,0,100)/100.0f);}
            else if (lfo_targets[i]==FILTERENVAMOUNT){filterenvamount=secure_lfo_with_mirrors(filterenvamount,lfo_out,0,100);}
            else if (lfo_targets[i]==FILTERA){filterA=secure_lfo_with_mirrors(filterA,lfo_out,0,100);}
            else if (lfo_targets[i]==FILTERD){filterD=secure_lfo_with_mirrors(filterD,lfo_out,0,100);}
            else if (lfo_targets[i]==FILTERS){filterS=secure_lfo_with_mirrors(filterS,lfo_out,0,100);}
            else if (lfo_targets[i]==FILTERR){filterR=secure_lfo_with_mirrors(filterR,lfo_out,0,100);}
            else if (lfo_targets[i]==LFORATE){lforate=secure_lfo_with_mirrors(lforate,lfo_out,0,100);} // careful to runaways
            else if (lfo_targets[i]==LFOTYPE){lfotype=(lfotype+(int)lfo_out*lfoamount)%5;}
            else if (lfo_targets[i]==LFOAMOUNT){lfoamount=secure_lfo_with_mirrors(lfoamount,lfo_out,0,100);} // careful to runaways
            else if (lfo_targets[i]==AMPA){ampA=secure_lfo_with_mirrors(ampA,lfo_out,0,100);}
            else if (lfo_targets[i]==AMPD){ampD=secure_lfo_with_mirrors(ampD,lfo_out,0,100);}
            else if (lfo_targets[i]==AMPS){ampS=secure_lfo_with_mirrors(ampS,lfo_out,0,100);}
            else if (lfo_targets[i]==AMPR){ampR=secure_lfo_with_mirrors(ampR,lfo_out,0,100);}
            else if (lfo_targets[i]==FX1){one=secure_lfo_with_mirrors(one,lfo_out,0,100);}
            else if (lfo_targets[i]==FX2){two=secure_lfo_with_mirrors(two,lfo_out,0,100);}
            else if (lfo_targets[i]==FX3){three=secure_lfo_with_mirrors(three,lfo_out,0,100);}
            else if (lfo_targets[i]==FX4){four=secure_lfo_with_mirrors(four,lfo_out,0,100);}
            for (int l=1;l<27;l++){
                if (lfo_targets[i]==l){ // letter vol
                    clips[l-1].vol=clips[l-1].vol+lfo_out;
                }
                else if (lfo_targets[i]==l+26){ // letter pan
                    clips[l-1].pan=clips[l-1].pan+lfo_out;
                }
            }
        }

        // Env (commons)
        env_out = env.Process();
        //env_out = ADSR.Process(true);
        osc.SetAmp(env_out);


        // Differentiating paths
        if (enginetype==SYNTH){
            // LFO
            lfo.SetAmp((float)lfoamount/100.0f*50.0f); // max amplitude = 50
            lfo_out = lfo.Process();
            for (int i=0;i<10;i++){
                if (lfo_targets[i]==PITCH){osc.SetFreq((float)secure_lfo_with_mirrors(synth_freq,lfo_out,10,3000));}
                else if (lfo_targets[i]==WAVEFORM){waveform=(waveform+1*lfoamount)%8; osc.SetWaveform(waveforms[waveform]);}
            }
            osc_out=osc.Process(); // added, not sure if existed before but seems raisonable...
            osc_outl = osc_out*vol[enginetype]/100.0f*(0.5+pan[enginetype]/100.0f);
            osc_outr = osc_out*vol[enginetype]/100.0f*(0.5-pan[enginetype]/100.0f);

            ps.SetTransposition((float)synth_pitchshift); 
            osc_outl = ps.Process(osc_outl); 
            osc_outr = ps.Process(osc_outr);

            if (filtertype==LOW)      {filter.Process(osc_outl); filter_outl = filter.Low();  filter.Process(osc_outr); filter_outr = filter.Low();}
            else if(filtertype==HIGH) {filter.Process(osc_outl); filter_outl = filter.High(); filter.Process(osc_outr); filter_outr = filter.High();}
            else if(filtertype==BAND) {filter.Process(osc_outl); filter_outl = filter.Band(); filter.Process(osc_outr); filter_outr = filter.Band();}
            else if(filtertype==NOTCH){filter.Process(osc_outl); filter_outl = filter.Notch();filter.Process(osc_outr); filter_outr = filter.Notch();}
            else if(filtertype==PEAK) {filter.Process(osc_outl); filter_outl = filter.Peak(); filter.Process(osc_outr); filter_outr = filter.Peak();}
            

            // Filter ADSR
            filter_env = filterADSR.Process(true);
            osc_outl=osc_outl*filter_env+filter_outl*(1.0f-filter_env);
            osc_outr=osc_outr*filter_env+filter_outr*(1.0f-filter_env);

            osc_outl=sfx_block(osc_outl);
            osc_outr=sfx_block(osc_outr);
        }

        else if (enginetype==DRUMS){
            lfo.SetAmp((float)lfoamount/100.0f*50.0f); // max amplitude = 50
            lfo_out = lfo.Process();
            for (int i=0;i<10;i++){
                if (lfo_targets[i]==PITCH){}
                else if (lfo_targets[i]==WAVEFORM){}
            }

            // All elements from the drum kit need to be processed here
            drums_outl=0;
            drums_outr=0;

            ps.SetTransposition((float)drums_pitchshift); 
            drums_outl = ps.Process(drums_outl); 
            drums_outr = ps.Process(drums_outr); 

            if (filtertype==LOW)      {filter.Process(drums_outl); filter_outl = filter.Low();  filter.Process(drums_outr); filter_outr = filter.Low();}
            else if(filtertype==HIGH) {filter.Process(drums_outl); filter_outl = filter.High(); filter.Process(drums_outr); filter_outr = filter.High();}
            else if(filtertype==BAND) {filter.Process(drums_outl); filter_outl = filter.Band(); filter.Process(drums_outr); filter_outr = filter.Band();}
            else if(filtertype==NOTCH){filter.Process(drums_outl); filter_outl = filter.Notch();filter.Process(drums_outr); filter_outr = filter.Notch();}
            else if(filtertype==PEAK) {filter.Process(drums_outl); filter_outl = filter.Peak(); filter.Process(drums_outr); filter_outr = filter.Peak();}

            // Filter ADSR
            filter_env = filterADSR.Process(true);
            drums_outl=drums_outl*filter_env+filter_outl*(1.0f-filter_env);
            drums_outr=drums_outl*filter_env+filter_outr*(1.0f-filter_env);

            drums_outl=sfx_block(drums_outl);
            drums_outr=sfx_block(drums_outr);
        }
        else if (enginetype==SAMPLER){
            lfo.SetAmp((float)lfoamount/100.0f*10.0f); // max amplitude = 10
            lfo_out = lfo.Process();
            for (int i=0;i<10;i++){
                if (lfo_targets[i]==PITCH){sampler_pitchshift=secure_lfo_with_mirrors(sampler_pitchshift,lfo_out,-10,10);}
                else if (lfo_targets[i]==START){
                    size_t start = clip_buffers[sc].GetValues(0); // start
                    size_t stop = clip_buffers[sc].GetValues(1); // stop
                    if (start+lfo_out*lfoamount<stop){
                        clip_buffers[sc].SetStart(start+lfo_out*lfoamount);
                    }
                    else{
                        clip_buffers[sc].SetStart(stop-lfo_out*lfoamount); // mirror
                    }
                }
                else if (lfo_targets[i]==STOP){
                    size_t start = clip_buffers[sc].GetValues(0); // start
                    size_t stop = clip_buffers[sc].GetValues(1); // stop
                    if (stop-lfo_out*lfoamount){
                        clip_buffers[sc].SetStop(stop-lfo_out*lfoamount);
                    }
                    else{
                        clip_buffers[sc].SetStop(start+lfo_out*lfoamount); // mirror
                    }
                }
            }
            sampler_outl = in[0][i]*vol[enginetype]/100.0f*(0.5+pan[enginetype]/100.0f);
            sampler_outr = in[1][i]*vol[enginetype]/100.0f*(0.5-pan[enginetype]/100.0f);

            ps.SetTransposition((float)sampler_pitchshift); 
            sampler_outl = ps.Process(sampler_outl); 
            sampler_outr = ps.Process(sampler_outr); 

            if (filtertype==LOW)      {filter.Process(sampler_outl); sampler_outl = filter.Low();  filter.Process(sampler_outr); sampler_outr = filter.Low();}
            else if(filtertype==HIGH) {filter.Process(sampler_outl); sampler_outl = filter.High(); filter.Process(sampler_outr); sampler_outr = filter.High();}
            else if(filtertype==BAND) {filter.Process(sampler_outl); sampler_outl = filter.Band(); filter.Process(sampler_outr); sampler_outr = filter.Band();}
            else if(filtertype==NOTCH){filter.Process(sampler_outl); sampler_outl = filter.Notch();filter.Process(sampler_outr); sampler_outr = filter.Notch();}
            else if(filtertype==PEAK) {filter.Process(sampler_outl); sampler_outl = filter.Peak(); filter.Process(sampler_outr); sampler_outr = filter.Peak();}
            
            sampler_outl=sfx_block(sampler_outl);
            sampler_outr=sfx_block(sampler_outr);
        }  

        // Live signals
        if (enginetype==SYNTH){
            out[0][i] += osc_outl*vol[enginetype]/100.0f*(0.5+pan[enginetype]/100.0f);
            out[1][i] += osc_outr*vol[enginetype]/100.0f*(0.5-pan[enginetype]/100.0f);
        }
        else if (enginetype==DRUMS){
            out[0][i] += drums_outl*vol[enginetype]/100.0f*(0.5+pan[enginetype]/100.0f);
            out[1][i] += drums_outr*vol[enginetype]/100.0f*(0.5-pan[enginetype]/100.0f);
        }
        else if (enginetype==SAMPLER && playing_direct){
            out[0][i] += sampler_outl*vol[enginetype]/100.0f*(0.5+pan[enginetype]/100.0f);
            out[1][i] += sampler_outr*vol[enginetype]/100.0f*(0.5-pan[enginetype]/100.0f);
        }

        // Recording signals - in clips and project
        // Clips
        int k=0;
        for(auto &buffer : clip_buffers)
        {
            float sample=0;
            if (enginetype==SYNTH){
                sample = buffer.Process((0.5 * osc_outl + 0.5 * osc_outr));
            }
            else if (enginetype==DRUMS){
                sample = buffer.Process((0.5 * drums_outl + 0.5 * drums_outr));
            }
            else if (enginetype==SAMPLER){
                sample = buffer.Process((0.5 * sampler_outl + 0.5 * sampler_outr));
            }

            out[0][i] += sample*clips[k].vol/100.0f*(0.5f+clips[k].pan/100.0f);
            out[1][i] += sample*clips[k].vol/100.0f*(0.5f-clips[k].pan/100.0f);
            k++;

            // Record in mono
            //float sample = buffer.Process((0.5 * in[0][i] + 0.5 * in[1][i]));
            // Record in Stereo !
            //clip_outl[k] = buffer.Process(in[0][i])*clips[k].vol/100.0f*(0.5+clips[k].pan/100.0f);
            //clip_outr[k] = buffer.Process(in[1][i])*clips[k].vol/100.0f*(0.5-clips[k].pan/100.0f);

            // Sum 'em up
            //out[0][i] += clip_outl[k]; 
            //out[1][i] += clip_outr[k];            
            
        }

        // Project
        /*projectl = project_buffer.Process(in[0][i])*projectvol/100.0f*(0.5+projectpan/100.0f);
        projectr = project_buffer.Process(in[1][i])*projectvol/100.0f*(0.5-projectpan/100.0f);
        out[0][i] += projectl; 
        out[1][i] += projectr; */

        float sample = project_buffer.Process((0.5f * out[0][i] + 0.5f * out[1][i])); // wont Larsen (a priori) bcs samplerbuffer.h well made...
        out[0][i] += sample*projectvol/100.0f*(0.5+projectpan/100.0f);
        out[1][i] += sample*projectvol/100.0f*(0.5-projectpan/100.0f);    
 

        out[0][i] *= speakers_vol/100.0f; // setting volume roughly
        out[1][i] *= speakers_vol/100.0f; // setting volume roughly

    }
}

int cc_channel_to_index(int ccNumber, int channel){
    int x=0;
    if (ccNumber==3){
        x=0;
    }
    else if (ccNumber==9){
        x=1;
    }
    else if (ccNumber == 14 || ccNumber==15){
        x=ccNumber-14+2;
    }
    else if (ccNumber >=20 && ccNumber<=31){
        x=ccNumber-20+4;
    }
    else if (ccNumber >=85 && ccNumber<=87){
        x=ccNumber-85+16;
    }
    else if (ccNumber ==89 || ccNumber==90){
        x=ccNumber-89+19;
    }
    else if (ccNumber >=102 && ccNumber<=119){
        x=ccNumber-102+21;
    }
    return x+channel*39;
}

// Typical Switch case for Message Type.
void HandleMidiMessage(MidiEvent m)
{
    switch(m.type)
    {
        case NoteOn:
        {
            NoteOnEvent p = m.AsNoteOn();
            env.Trigger();
            //ADSR.Retrigger(true);
            filterADSR.Retrigger(true);
            // This is to avoid Max/MSP Note outs for now..
            if(m.data[1] != 0)
            {
                p = m.AsNoteOn();
                synth_freq = mtof(p.note);
                osc.SetFreq(synth_freq);
                osc.SetAmp((p.velocity / 127.0f));
            }
        }
        break;
        case ControlChange:
        {
            ControlChangeEvent p = m.AsControlChange();

            if (p.channel==15 && p.control_number==105){
                if (now-last_time_pedal>latency){
                    for (int l=0;l<26;l++){
                        if (p.value==127 && clip_buffers[l].IsEmpty() && !clip_buffers[l].IsPlaying() && !clip_buffers[l].IsRecording()){
                            clip_buffers[l].Play(false);
                            clip_buffers[l].Record();
                            break;
                        }
                        else if (p.value==0 && clip_buffers[l].IsRecording()){
                            clip_buffers[l].Record(false);
                            clip_buffers[l].Play();
                            clip_buffers[l].AdVitamAeternamLoops();
                            break;
                        }
                    }
                    last_time_pedal =System::GetNow();
                }
            }
            else{
                phy_ctrl[cc_channel_to_index(p.control_number,p.channel)].previous_value = phy_ctrl[cc_channel_to_index(p.control_number,p.channel)].value;

                if ((p.value >= 120) && (cc_channel_to_index(p.control_number,p.channel) >= 2)) phy_ctrl[cc_channel_to_index(p.control_number,p.channel)].value = p.value - 128; // reverse for pots and encoders  
                else phy_ctrl[cc_channel_to_index(p.control_number,p.channel)].value = p.value;

                hw.PrintLine("%s : %d", phy_ctrl[cc_channel_to_index(p.control_number,p.channel)].name, phy_ctrl[cc_channel_to_index(p.control_number,p.channel)].value);
            }                
            /*switch(cc_channel_to_index(p.control_number,p.channel))
            {
                case 1:
                    // CC 1 for cutoff.
                    filter.SetFreq(mtof((float)p.value));
                    break;
                case 2:
                    // CC 2 for res.
                    filter.SetRes(((float)p.value / 1023.0f));
                    break;
                default: break;
            }*/

            break;
        }
        default: break;
    }
}

void Midi_config()
{
    MidiUartHandler::Config midi_config; // midi keyboard and arduino
    midi_config.transport_config.periph = UartHandler::Config::Peripheral::USART_1;
    midi_config.transport_config.rx = {DSY_GPIOB, 7};
    midi_config.transport_config.tx = {DSY_GPIOB, 6};
    midi.Init(midi_config);
    midi.StartReceive();
}


// Main -- Init, and Midi Handling
int main(void)
{
    // Init
    hw.Init();
    hw.StartLog(false);

    for(auto &buffer : clip_buffers)
    {
        buffer.Init();
    }

    project_buffer.Init();

    // Synthesis
    osc.Init(SAMPLE_RATE);
    osc.SetWaveform(waveforms[0]);
    ps.Init(SAMPLE_RATE);

    
    // Envelope
    env.Init(SAMPLE_RATE);
    //Envelope attack and decay times
    env.SetTime(ADENV_SEG_ATTACK, ampA/100.0f);
    env.SetTime(ADENV_SEG_DECAY, ampD/100.0f);
    //Minimum and maximum envelope values
    env.SetMin(0.0f);
    env.SetMax(1.f);
    env.SetCurve(0); // linear
    
    
    // Enveloppe
    //ADSR.Init(SAMPLE_RATE);
    
    // LFO
    lfo.Init(SAMPLE_RATE);
    lfo.SetWaveform(waveforms[0]);

    // Filter
    filter.Init(SAMPLE_RATE);
    filterADSR.Init(SAMPLE_RATE);

    // Effects
    comp.Init(SAMPLE_RATE);
    over.Init();
    phas.Init(SAMPLE_RATE);
    chor.Init(SAMPLE_RATE);
    res.Init(0,10,SAMPLE_RATE); // resolution chosen randomly...
    red.Init(SAMPLE_RATE);
    delMems[0].Init();
    delMems[1].Init();
    delay[0].del=&delMems[0];
    delay[1].del=&delMems[1];
    rev.Init(SAMPLE_RATE);

    hw.StartAudio(AudioCallback);

    filter.SetFreq(20000.0f); // to avoid high noise at startup
    filterADSR.SetAttackTime(0.0f);
    filterADSR.SetDecayTime(0.0f);
    filterADSR.SetSustainLevel(0.0f);
    filterADSR.SetReleaseTime(0.0f);

    //Envelope attack and decay times
    /*ADSR.SetAttackTime(0.0f);
    ADSR.SetDecayTime(0.0f);
    ADSR.SetSustainLevel(0.0f);
    ADSR.SetReleaseTime(0.0f);*/

    Midi_config();

    System::Delay(1000);

    for(;;)
    {
        midi.Listen();
        while(midi.HasEvents()){now=System::GetNow(); HandleMidiMessage(midi.PopEvent()); UpdateParameters(sc,sp);}
    }
}
