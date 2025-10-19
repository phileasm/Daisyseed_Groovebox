# Daisyseed_Groovebox
This DIY Daisy Seed groovebox combines an MPE synth, drums, a sampler, some kind of sequencer, a filter, an LFO, an envelope and 8 effects.

The project is still very much work in progress so feel free to report bugs and suggest modifications (highly appreciated in fact).

![front_annotated](https://github.com/user-attachments/assets/2fbd9647-8911-49e0-98c0-41c866703588)

It uses Arduino Mega and 3 multiplexers to get buttons and MIDI inputs. Then data is sent to the 2 Daisy Seeds where it triggers things. Audio input is directly sent to the Daisy Seeds. Finally audio is sent to jacks.

![back_annotated](https://github.com/user-attachments/assets/89288b68-d69c-4aa6-b0b2-1b10d8757c5b)

I'll try to upload a wiring diagram in a few weeks but if you really can't wait, you should be able to reverse engineer the code to deduce how everything's connected. Have fun !)

To get started, follow the instructions to install the environment needed for editing Daisyseed files : https://daisy.audio/tutorials/cpp-dev-env

# Work in progress :
- Only one Daisy Seed is connected and handles the whole process, which is not ideal (glitches when clips playing > 3 or 4 ...) => need to parallel processing with the second Daisy Seed
- Speakers and headphone output is the same signal. It would be nice to be able to hear different things, like sound previews on headphones only, etc
- Add stereo to some effects (delay, verb, chorus ?, ...)
- 'Elektron performance mode'-like function : letter + filter, effect, ... buttons to apply the desired sound modification to the clip. If rec button is off don't record that change, just apply it live ?
- Make the last effects knob the Amount knob
- Set good default values for effects
- Undo/Redo knobs
- MPE Midi
- Ease the computation cost of effects to be able to combine them
- Saving projects and presets on the SD card + Access external samples with undo/redo arrows ?
- Adjust LFO coefficients that modify parameters (pitch is to much like this ___|¨¨¨¨)
- Change effect button trig mode (check button value rather than waiting some amount of time)
- Magic buttons (small ones in top right corners of each module) must randomize the parameters of the corresponding module
- Make knob speed change with how fast it's turned (if turned quite fast change the values even faster)
- Filter envelope
- Drums
- Test ADSR for Synth and Drums
- When tweaking the stop of the sample, play just the last second or something, to hear whats modified
- Clarify the enginetype=SAMPLER state because can i play the signal that's coming IN while playing what's been recorded or with synth for example ? Would be nice to be able to play live with some live audio that comes into the device ...
- Add the following combination : suppr + selected clip (sc) + pitch or other lfo-modded parameters to reset the said parameter
- Change values of the effects only when the corresponding effect button is held
- Smooth knob change
- Smooth clip attack (cliping)
- Allow the sample length to be very small to be able to play the waveform like a synth
- Overdubbing (play+rec+letter)
- Make the sample playable at different pitches with the A,B,C,... keys (enter and leave the mode with letter+synth, where letter is the clip on which sampler is set) and different rhythms : A=1/2 note, B=1/4 note, ...
