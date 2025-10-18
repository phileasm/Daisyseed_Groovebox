#define ENCODER_OPTIMIZE_INTERRUPTS
#include <Encoder.h>

#include <MIDI.h>
#include <midi_Defs.h>
#include <midi_Message.h>
#include <midi_Namespace.h>
#include <midi_Settings.h>

MIDI_CREATE_INSTANCE(HardwareSerial, Serial3, MIDI);

// for averaging pot values
const float alpha = 0.4; // higher values = worse filtering but lower latency

const int muxPinSelectors[4] = {16,17,20,21};
const int muxSigPins[3] = {A7,A8,A9};

const int num_pots = 2;
const int num_encoders = 22;
const int num_buttons = 55;

// debounce for encoders
const unsigned long shortDebounceDelay = 100; // ms - to avoid bounce back
const unsigned long longDebounceDelay = 1000; // ms - read less often

// Define encoders
Encoder encoders[num_encoders] = {
  Encoder(A12,A13),// 0 - pitch
  Encoder(52,53),  // 1 - waveform
  Encoder(46,47),  // 2 - startstop
  Encoder(44,45),  // 3 - volpan
  Encoder(50,51),  // 4 - filter Cutoff
  Encoder(48,49),  // 5 - filter res
  Encoder(35,34),  // 6 - filter amount
  Encoder(43,42),  // 7 - A filter
  Encoder(40,41),  // 8 - D filter
  Encoder(39,38),  // 9 - S filter
  Encoder(37,36),  // 10- R filter
  Encoder(30,31),  // 11- lfo rate
  Encoder(27, 26), // 12- lfo type
  Encoder(22, 23), // 13- lfo amount
  Encoder(33,32),  // 14- A env
  Encoder(28, 29), // 15- D env
  Encoder(24, 25), // 16- S env
  Encoder(A10,A11),// 17- R env
  Encoder(A5,A6),  // 18- 1 fx
  Encoder(9,8),    // 19- 2 fx
  Encoder(10,11),  // 20- 3 fx
  Encoder(12,13),  // 21- 4 fx
};

struct DictionaryEntry {
  const char* name;
  int muxPin;
  int muxChannel;
  int state;
  int previous_state;
  unsigned long lastDebounceTime; // for encoders
  int midiChannel;
  int ccNumber;
};

DictionaryEntry controls[] = {
  // INPUT AND SPEAKERS LVL
  // name,0,pin,state,previous state, 0, channel, cc number
  {"headphoneslvl",0, A14, 0, 0, 0, 1, 3},             // 1
  {"speakerslvl",0, A15, 0, 0, 0, 1, 9},               // 2

  //ENCODERS (only relative state -1/0/1)
  // name,0, encoder index in the list above, state, previous_state, lastDebounceTime, channel, cc number
  {"pitch",0,0,0,0,0,1,14},                            // 3
  {"waveform",0,1,0,0,0,1,15},                         // 4
  {"startstop",0,2,0,0,0,1,20},                        // 5
  {"volpan",0,3,0,0,0,1,21},                           // 6
  {"filterCutoff",0,4,0,0,0,1,22},                     // 7
  {"filterRes",0,5,0,0,0,1,23},                        // 8
  {"filterEnvamount",0,6,0,0,0,1,24},                  // 9
  {"filterA",0,7,0,0,0,1,25},                          // 10
  {"filterD",0,8,0,0,0,1,26},                          // 11
  {"filterS",0,9,0,0,0,1,27},                          // 12
  {"filterR",0,10,0,0,0,1,28},                         // 13
  {"lfoRate",0,11,0,0,0,1,29},                         // 14
  {"lfoType",0,12,0,0,0,1,30},                         // 15
  {"lfoAmount",0,13,0,0,0,1,31},                       // 16
  {"ampA",0,14,0,0,0,1,85},                            // 17
  {"ampD",0,15,0,0,0,1,86},                            // 18
  {"ampS",0,16,0,0,0,1,87},                            // 19
  {"ampR",0,17,0,0,0,1,89},                            // 20
  {"1knob",0,18,0,0,0,1,90},                           // 21
  {"2knob",0,19,0,0,0,1,102},                          // 22
  {"3knob",0,20,0,0,0,1,103},                          // 23
  {"4knob",0,21,0,0,0,1,104},                          // 24

  // BUTTONS
  // mux pin number, muxChannel number,  state, previous state, 0, channel, cc number
  {"project", A7, 3, 0, 0, 0, 1, 105},                 // 25
  {"play", A7, 2, 0, 0, 0, 1, 106},                    // 26
  {"stop", A7, 1, 0, 0, 0, 1, 107},                    // 27
  {"rec", A7, 0, 0, 0, 0, 1, 108},                     // 28
  {"synth", A7, 6, 0, 0, 0, 1, 109},                   // 29
  {"drums", A7, 5, 0, 0, 0, 1, 110},                   // 30
  {"sample", A7, 4, 0, 0, 0, 1, 111},                  // 31
  {"loop", A7, 7, 0, 0, 0, 1, 112},                    // 32
  {"random", A7, 8, 0, 0, 0, 1, 113},                  // 33
  {"A", A7, 9, 0, 0, 0, 1, 114},                       // 34
  {"B", A7, 10, 0, 0, 0, 1, 115},                      // 35
  {"C", A7, 11, 0, 0, 0, 1, 116},                      // 36
  {"D", A7, 12, 0, 0, 0, 1, 117},                      // 37
  {"E", A7, 13, 0, 0, 0, 1, 118},                      // 38
  {"F", A7, 14, 0, 0, 0, 1, 119},                      // 39
  {"G", A8, 15, 0, 0, 0, 2, 3},                        // 40
  {"H", A8, 14, 0, 0, 0, 2, 9},                        // 41
  {"I", A8, 13, 0, 0, 0, 2, 14},                       // 42
  {"J", A8, 12, 0, 0, 0, 2, 15},                       // 43
  {"K", A8, 11, 0, 0, 0, 2, 20},                       // 44
  {"L", A8, 10, 0, 0, 0, 2, 21},                       // 45
  {"M", A8, 9, 0, 0, 0, 2, 22},                        // 46
  {"N", A8, 8, 0, 0, 0, 2, 23},                        // 47
  {"O", A8, 7, 0, 0, 0, 2, 24},                        // 48
  {"P", A8, 6, 0, 0, 0, 2, 25},                        // 49
  {"Q", A8, 5, 0, 0, 0, 2, 26},                        // 50
  {"R", A8, 4, 0, 0, 0, 2, 27},                        // 51
  {"S", A8, 3, 0, 0, 0, 2, 28},                        // 52
  {"T", A8, 2, 0, 0, 0, 2, 29},                        // 53
  {"U", A8, 1, 0, 0, 0, 2, 30},                        // 54
  {"V", A8, 0, 0, 0, 0, 2, 31},                        // 55
  {"W", A9, 15, 0, 0, 0, 2, 85},                       // 56
  {"X", A9, 14, 0, 0, 0, 2, 86},                       // 57
  {"Y", A9, 13, 0, 0, 0, 2, 87},                       // 58
  {"Z", A9, 12, 0, 0, 0, 2, 89},                       // 59
  {"targetlfo",A9,0 , 0, 0, 0, 2, 90},                 // 60
  {"suppr",A9,9, 0, 0, 0, 2, 102},                     // 61
  {"1button", A9, 1, 0, 0, 0, 2, 103},                 // 62
  {"2button", A9, 2, 0, 0, 0, 2, 104},                 // 63
  {"3button", A9, 3, 0, 0, 0, 2, 105},                 // 64
  {"4button", A9, 4, 0, 0, 0, 2, 106},                 // 65
  {"5button", A9, 5, 0, 0, 0, 2, 107},                 // 66
  {"6button", A9, 6, 0, 0, 0, 2, 108},                 // 67
  {"7button", A9, 7, 0, 0, 0, 2, 109},                 // 68
  {"8button", A9, 8, 0, 0, 0, 2, 110},                 // 69
  {"leftarrow",A9,11, 0, 0, 0, 2, 111},                // 70
  {"rightarrow",A9,10, 0, 0, 0, 2, 112},               // 71
  {"magicsource", 0, 6, 0, 0, 0, 2, 113},              // 72
  {"magicfilter", 0, 7, 0, 0, 0, 2, 114},              // 73
  {"magiclfo",0,A0, 0, 0, 0, 2, 115},                  // 74
  {"magicamp",0,A1, 0, 0, 0, 2, 116},                  // 75
  {"magicfx",0,2, 0, 0, 0, 2, 117},                    // 76

  {"cutoffclic", 0, 5, 0, 0, 0, 2, 118},               // 77
  {"startstopclic", 0, 3, 0, 0, 0, 2, 119},            // 78
  {"volpanclic", 0, 4, 0, 0, 0, 3, 3}                  // 79
};

void setup() {

  // muxPinSelectors
  for (int i = 0; i < 4; i++) {
      pinMode(muxPinSelectors[i], OUTPUT);
  }
  
  // Encoders done in the Encoder.h library

  // Buttons via Multiplexer
  for (int i = 0; i < 3; i++) {
      pinMode(muxSigPins[i], INPUT_PULLUP);
  }

  //  Additional buttons
  pinMode(A0,INPUT_PULLUP);
  pinMode(A1,INPUT_PULLUP);
  pinMode(2,INPUT_PULLUP);
  pinMode(3,INPUT_PULLUP);
  pinMode(4,INPUT_PULLUP);
  pinMode(5,INPUT_PULLUP);
  pinMode(6,INPUT_PULLUP);
  pinMode(7,INPUT_PULLUP);
  
  // Potentiometers
  pinMode(A14,INPUT); // headphones lvl
  pinMode(A15,INPUT); // speakers lvl

  // MIDI
  MIDI.begin(MIDI_CHANNEL_OMNI);
  Serial3.begin(31250); // receiving from midi_keyboard and sending notes + added cc from arduino to daisy seed
}


void loop() {
  // Encoders
  for (int i = 0; i < num_encoders; i++) {
    controls[i+num_pots].state=0; // reset state
    int reading=sign(encoders[i].readAndReset()); // to ensure -1/0/1
    unsigned long currentTime = millis();

    // Check if value changed AND debounce time has passed
    if (reading!=0 && (
      (currentTime - controls[i+num_pots].lastDebounceTime > longDebounceDelay) || // read less often
      ((reading!=controls[i+num_pots].previous_state)&&(currentTime - controls[i+num_pots].lastDebounceTime > shortDebounceDelay)))){ // avoid bounce back during small period
          controls[i+num_pots].lastDebounceTime = currentTime;
          controls[i+num_pots].previous_state=controls[i+num_pots].state;
          controls[i+num_pots].state=reading;
    }
  }

  // Buttons
  for (int i = 0; i<num_buttons; i++){
    int muxPin = controls[i+num_pots+num_encoders].muxPin;
    int muxChannel = controls[i+num_pots+num_encoders].muxChannel;

    int buttonState;
    if (muxPin!=0){ // select muxChannel on mux if needed
      digitalWrite(muxPinSelectors[0], !!(muxChannel & 0x01));
      digitalWrite(muxPinSelectors[1], !!(muxChannel & 0x02));
      digitalWrite(muxPinSelectors[2], !!(muxChannel & 0x04));
      digitalWrite(muxPinSelectors[3], !!(muxChannel & 0x08));
      buttonState = (analogRead(muxPin) < 100) ? 1 : 0; // can't read with digital because released is around 240 so analogRead
    }
    else{
      buttonState = 1-digitalRead(muxChannel);
    }
    controls[i+num_pots+num_encoders].previous_state=controls[i+num_pots+num_encoders].state;
    controls[i+num_pots+num_encoders].state=sign(buttonState); 
  }

  // Headphones lvl - exponential averaging
  controls[0].previous_state=controls[0].state;
  controls[0].state = alpha * analogRead(A14)/4 + (1 - alpha) * controls[0].state;

  // Speakers lvl - exponential averaging
  controls[1].previous_state=controls[1].state;
  controls[1].state = alpha * analogRead(A15)/4 + (1 - alpha) * controls[1].state;


  // Echo everything from midi_keyboard
  if (MIDI.read()){
    MIDI.send(MIDI.getType(), MIDI.getData1(), MIDI.getData2(), MIDI.getChannel());
  }

  // Add CC Messages from Arduino | Blocks of 2 bytes = 1 byte of identification, 1 bytes of value
  for (int i = 0; i < num_pots+num_encoders+num_buttons; i++) {
    if (((i<=1 || i>=24) && controls[i].state!=controls[i].previous_state) || ((i>1 && i<24)&&(controls[i].state!=0))){ // for encoders always compare to neutral state (not to previous)
      if (i<= 1){
        MIDI.sendControlChange(controls[i].ccNumber, controls[i].state*100/255, controls[i].midiChannel); // CC number, value, channel
        
      }
      else if (i>1 && i<24){
        MIDI.sendControlChange(controls[i].ccNumber, controls[i].state, controls[i].midiChannel); // CC number, value, channel
        MIDI.sendControlChange(controls[i].ccNumber, 0,                 controls[i].midiChannel);
      }
      else {
        MIDI.sendControlChange(controls[i].ccNumber, controls[i].state, controls[i].midiChannel); // CC number, value, channel
      }
    }
  }
}


int sign(int x) {
  return (x > 0) - (x < 0);
}
