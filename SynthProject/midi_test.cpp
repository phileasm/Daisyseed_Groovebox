#include "daisy_seed.h"
#include "daisysp.h"
#include <string>

using namespace daisy;
using namespace daisysp;

DaisySeed hw;
MidiUartHandler midi;
Oscillator osc;
Svf        filt;

void AudioCallback(AudioHandle::InputBuffer  in,
                   AudioHandle::OutputBuffer out,
                   size_t                    size)
{
    float sig;
    for(size_t i = 0; i < size; i++)
    {
        sig = osc.Process();
        filt.Process(sig);
        for(size_t chn = 0; chn < 4; chn++)
        {
            out[chn][i] = filt.Low();
        }
    }
}

// Typical Switch case for Message Type.
void HandleMidiMessage(MidiEvent m)
{
    switch(m.type)
    {
        case NoteOn:
        {
            NoteOnEvent p = m.AsNoteOn();
            // This is to avoid Max/MSP Note outs for now..
            if(m.data[1] != 0)
            {
                p = m.AsNoteOn();
                osc.SetFreq(mtof(p.note));
                osc.SetAmp((p.velocity / 127.0f));
            }
        }
        break;
        case ControlChange:
        {
            ControlChangeEvent p = m.AsControlChange();
            switch(p.control_number)
            {
                case 1:
                    // CC 1 for cutoff.
                    filt.SetFreq(mtof((float)p.value));
                    break;
                case 2:
                    // CC 2 for res.
                    filt.SetRes(((float)p.value / 127.0f));
                    break;
                default: break;
            }
            break;
        }
        default: break;
    }
}


// Main -- Init, and Midi Handling
int main(void)
{
    // Init
    float samplerate;
    hw.Init();
    hw.StartLog(false);
    samplerate = hw.AudioSampleRate();

    // Synthesis
    osc.Init(samplerate);
    osc.SetWaveform(Oscillator::WAVE_POLYBLEP_SAW);
    filt.Init(samplerate);

    // Start stuff.
    MidiUartHandler::Config midi_config; // midi keyboard
    midi_config.transport_config.periph = UartHandler::Config::Peripheral::USART_2;//USART_3;
    midi_config.transport_config.rx = {DSY_GPIOA, 3};//{DSY_GPIOC, 11};
    midi_config.transport_config.tx = {DSY_GPIOA, 2};//{DSY_GPIOC, 10};
 
    midi.Init(midi_config);
    midi.StartReceive();
    hw.StartAudio(AudioCallback);
    for(;;)
    {
        midi.Listen();
        // Handle MIDI Events
        while(midi.HasEvents())
        {
            hw.PrintLine("MIDI note detected !");
            HandleMidiMessage(midi.PopEvent());
        }
    }
}
