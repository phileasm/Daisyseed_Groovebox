# Daisyseed_Groovebox
This DIY Daisy Seed groovebox combines an MPE synth, drums, a sampler and some kind of sequencer.
It uses Arduino Mega and 3 multiplexers to get buttons and MIDI inputs. Then data is sent to the 2 Daisy Seeds where it triggers things. Audio input is directly sent to the Daisy Seeds. Finally audio is sent to jacks.

![alt text](https://github.com/phileasm/Daisyseed_Groovebox/Pictures/front_annotated.jpg "Front")

Current achievements :
- 

Goals :
- Only one Daisy Seed is connected and handles the whole process, which is not ideal (glitches when clips playing > 3 or 4 ...) => need to parallel processing with the second Daisy Seed

