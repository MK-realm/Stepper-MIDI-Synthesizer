# STM32 MIDI Stepper Motor Instrument

Turns MIDI notes into music played by four NEMA 17 stepper motors.
Each note becomes a STEP pulse frequency — the motors physically "sing" the melody, the sound is pure mechanics.

## Features

- **4-voice polyphony** — one motor per voice, up to 4 simultaneous notes
- **Native USB-MIDI device** — no serial bridges, no firmware tricks;
  plug in and play from any DAW or MIDI keyboard
- **Hardware-timed STEP pulses** — all 4 channels on hardware PWM timers;
  near-zero CPU load
- **Glissando** — motors glide smoothly between notes instead of jumping
- **Smart ENABLE control** — drivers are powered only while notes are
  active; motors are cool and silent at idle

## Hardware

- STM32F405RG (168 MHz, HSE 8 MHz + PLL)a
- 4 × NEMA 17 stepper motors
- CNC Shield V3 with 4 × A4988 drivers
- 12 V external power supply
- Enclosure: all electronics and motors inside; only **two cables** leave
  the box:
  - **USB** → computer (MIDI data + logic power)
  - **AC cord** → wall outlet (motor supply)

## Construction
The whole instrument lives in a **wooden enclosure**:
<p align="center">
  <img src="docs/enclosure_front.jpg" alt="enclosure_front" width="600">
</p>

- **Four NEMA 17 motors are screwed directly to the wooden box** — the wood
  acts as a natural resonator, so each motor's mechanical hum has its own
  acoustic character.
- A **resonance hole** in the enclosure lets the sound out and reinforces
  the low frequencies — the box works like a small acoustic chamber.
- The electronics (STM32 board, CNC Shield with A4988 drivers) are mounted
  **inside the box**, hidden from view.
- A single **power switch** on the outside wall turns the instrument on
  and off.
### Pinout
The table below shows the final pin mapping used in this build. All STEP signals are driven by hardware timers in PWM mode; ENABLE is a shared GPIO output (active LOW).

| Signal | MCU pin | Timer / channel | Method                  |
|--------|---------|-----------------|-------------------------|
| X.STEP | PA6     | TIM3_CH1        | Hardware PWM            |
| Y.STEP | PA7     | TIM14_CH1       | Hardware PWM            |
| Z.STEP | PA2     | TIM2_CH3        | Hardware PWM            |
| A.STEP | PA3     | TIM5_CH4        | Hardware PWM            |
| ENABLE | PA8     | GPIO            | Active LOW, shared      |

## How It Works

1. The STM32 enumerates as a standard USB-MIDI class device.
2. Incoming Note On/Off events are parsed in
   `USBD_MIDI_DataInHandler()`.
3. Each note is assigned to the first free voice (motor).
4. The note is converted to frequency:
   `f = 440 · 2^((note + octaveShift − 69) / 12)`, clamped to 20–2000 Hz.
5. The frequency is applied to the corresponding hardware PWM timer
   (ARR/CCR update); each pin produces a 50% duty square wave.
6. `UpdateGlissando()` ramps the actual frequency toward the target in
   fixed steps — motors slide into each note instead of snapping.
   This gives the synthesizer a distinctive tonal character.

## Supported MIDI Messages

| Message | Handling |
|---|---|
| Note On (velocity > 0) | Assigns note to a free voice |
| Note On with velocity = 0 | Treated as Note Off |
| Note Off | Releases the voice, target freq → 0 |

## Tuning Tips

- Every motor has a resonant frequency that sounds unpleasant — on my
  motors it sits around **E3–F#3**. Either transpose those notes in your
  MIDI files or mount the motors on a damping surface.
- The glissando step (15 Hz per 5 ms update) is adjustable in
  `UpdateGlissando()` for faster or slower transitions.
- The octave shift (`OCTAVE_SHIFT = −12`) keeps frequencies in the motors'
  comfortable range — tweak it to taste.

