# Daisyseed_Groovebox
This DIY Daisy Seed groovebox combines an MPE synth, drums, a sampler, some kind of sequencer, a filter, an LFO, an envelope and 8 effects.

![front_annotated](https://github.com/user-attachments/assets/2fbd9647-8911-49e0-98c0-41c866703588)

It uses Arduino Mega and 3 multiplexers to get buttons and MIDI inputs. Then data is sent to the 2 Daisy Seeds where it triggers things. Audio input is directly sent to the Daisy Seeds. Finally audio is sent to jacks.

<img width="4032" height="2180" alt="back_annotated" src="https://github.com/user-attachments/assets/89288b68-d69c-4aa6-b0b2-1b10d8757c5b" />

Current achievements :
- 

Goals :
- Only one Daisy Seed is connected and handles the whole process, which is not ideal (glitches when clips playing > 3 or 4 ...) => need to parallel processing with the second Daisy Seed

