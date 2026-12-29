# Midi-Wind-Shell

<p align="center">
<img width="800" src="doc/assets/images/shell.jpg">
</p>

This wind MIDI controller is housed inside a shell. It was designed and built in 2011 using an Arduino Mini 04. Other microcontrollers may also work, provided they have at least two analog inputs and twelve digital GPIO pins.
It can send a root note plus up to three additional notes (four notes in total) to an external synthesizer.

Breath pressure controls the volume (MIDI CC 7), and the mouthpiece is mounted on top of the shell.
<p align="center">
<img width="400" src="doc/assets/images/mouth.jpg">
</p>

The breath sensor is an optical design made from an LED, a photoresistor, and a dark barrier. Breath moves the barrier, changing how much light from the LED reaches the photoresistor.

<p align="center">
<img width="400" src="doc/assets/images/wind_1.jpg">
</p>

<p align="center">
<img width="400" src="doc/assets/images/wind_2.jpg">
</p>

Inside the shell, a soft potentiometer provides pitch modulation.
<p align="center">
<img width="400" src="doc/assets/images/pitch.jpg">
</p>

A simple 8×2 character LCD with a parallel interface displays the breath volume bar on the first row and the pitch-bend bar on the second.

<p align="center">
<img width="400" src="doc/assets/images/display.jpg">
</p>

A five-way joystick selects the root note and note cluster. It also lets you configure the MIDI channel, pitch-bend range, and pitch-bend message format (MSB and LSB, or MSB only).

<p align="center">
<img width="400" src="doc/assets/images/joystick.jpg">
</p>

## v4.1 - 2026-12-29

Download [v4.1.hex](firmware/v4.1.hex) for Arduino Mini ATmega168.

- Hold the joystick to step through root notes or clusters every 500 ms. In the setup menu, the repeat interval is one second.
- The tuning page labels middle C (MIDI note 60) as C3. This changes only the displayed octave.

## v4.0 - 2026-12-19

Download [v4.0.hex](firmware/v4.0.hex) for Arduino Mini ATmega168.

### STORM modes

Blow to play a random sequence. More pressure makes the notes shorter and faster. Durations range from 360-600 ms at the softest attack to 36-60 ms at maximum pressure. Each note receives a Note Off before the next starts. Stop blowing to end the sequence immediately.

From single-note mode, move the joystick left to select STORM 0, then STORM 1 and STORM 2. Move right to return to the single note and continue to the chords. Up and Down change the base note.

Each band spans four semitones on either side of its center. With MIDI note 60 as the base, the available pitches are:

| Mode | Bands | MIDI notes |
| --- | --- | --- |
| STORM 0 | Base | 56-64 |
| STORM 1 | Base and lower octave | 44-52, 56-64 |
| STORM 2 | Base, lower and upper octaves | 44-52, 56-64, 68-76 |

Pitches outside the MIDI range of 0-127 are excluded.

## v3.8 - 2026-12-14

Download [v3.8.hex](firmware/v3.8.hex) for Arduino Mini ATmega168.

- Change the root note or chord while blowing. On the first tap and every automatic repeat, the previous notes are released and the new notes start at zero volume. A 90 ms attack filter brings the volume back up.
- Play softly at the attack threshold. Notes start 100 ADC counts above the breath baseline and release at 50 counts above it. A 60 ms low-pass filter smooths MIDI volume during sustained notes.
- Tap and release the joystick center with the mouthpiece at rest to reset the breath baseline. The display briefly shows `*RESET*`. Hold the center for one second to enter setup.
- Read standard chord symbols on the display. The selected root or chord stays visible for three seconds after joystick release. Held directions repeat once per second.

## v3.7 - 2026-11-30

Download [v3.7.hex](firmware/v3.7.hex) for Arduino Mini ATmega168.

The chord catalogue now contains single-note mode, twelve dyads, six triad types and ten four-note chord types with inversions. Playback is limited to four notes including the played root. Signed semitone distances support voicings below the root. See the [complete chord catalogue](doc/chord-catalogue.md) for selection IDs, intervals and LCD layout. This replaces the previous cluster numbering.

The setup menu has five items: pitch-bend range, MIDI channel, pitch-bend format, `CC7 min`, and `culisse`. On the `culisse` page, Left selects `UP` (increasing soft-pot ADC raises pitch) and Right selects `DOWN` (increasing ADC lowers pitch). `DOWN` is the default. The pitch bar always retains at least one visible pixel column.

Press the center button to exit setup and save all five settings to EEPROM. They are restored at power-on. Unchanged settings are not rewritten; an empty or invalid EEPROM record leaves the startup defaults in place. Powering off before exiting setup discards unsaved changes.

During performance, pressure within 18 ADC counts of the current zero is automatically recalibrated after five seconds with a maximum spread of two ADC counts. Movement outside that tolerance restarts the interval; entering setup cancels it. Each automatic recalibration closes active notes on their original channel, sends individual Note Off messages for all 128 notes on the current MIDI channel, and resets CC7 to its configured minimum. The pressure baseline itself is recalibrated at startup and is not saved to EEPROM.

## v3.6 - 2026-11-29

The release identifier is defined in `include/config.h`. Download [v3.6.hex](firmware/v3.6.hex) for Arduino Mini ATmega168.

The setup menu now has a fourth item, `CC7 min`. Use Up/Down to select it, Left/Right to change the value from 0 to 127, and the center button to exit. The default is 0; the setting is kept until power-off and is not saved to EEPROM. All outgoing CC7 messages respect this minimum, including setup and playback resets. Other MIDI controllers and Note Off velocities are unaffected.

The 100 ms fade has been removed from the current source. When breath reaches zero, the controller immediately sends the selected CC7 minimum followed by Note Off for every active note on its original channel. Breath detection remains independent of the CC7 minimum. A nonzero minimum allows the synthesizer's own release envelope to remain audible.

## R3.5 Y26 - 2026-11-27

The release identifier is defined in `include/config.h`. The compiled firmware for Arduino Mini ATmega168 is [R3.5_Y26.hex](firmware/R3.5_Y26.hex).

- Fixed stuck notes after multiple root-note or chord selections: Note Off now uses the exact sounding notes and their original channel.
- Added a non-blocking 100 ms volume fade at the end of every breath, followed by Note Off for every active note, including small volume changes inside the controller deadband.
- Prevented out-of-range chord tones from corrupting MIDI messages.
- Removed serial debug text from the MIDI output.
- Synchronized pitch centering and pitch-bend range with the synthesizer when leaving setup or changing MIDI channel.
- Reworked setup as a non-blocking menu with a debounced center button. Holding the center button no longer repeatedly opens and closes setup; playing resumes on the next loop after exit if breath is present.
- Preserved startup breath calibration when entering setup, made joystick repeat timing rollover-safe, and fitted all four chord intervals on the LCD.
- Reduced static RAM usage to 714 bytes out of 1024, compared with 795 bytes in the reviewed working copy.

### Regression checks

The host tests compile the actual firmware against simulated Arduino inputs and capture outgoing MIDI bytes. They cover repeated joystick selection, exact Note Off matching, every MIDI root with every catalogue entry, immediate breath-end CC7/Note Off ordering, CC7 minimum bounds and menu controls, rapid reattack, menu navigation, channel configuration, and playback after setup.

From the repository root with a C++11 compiler:

```powershell
g++ -std=c++11 -Wall -Wextra -static -Itest/host -Iinclude test/host/regression.cpp -o .pio/regression.exe
& .pio/regression.exe
```

Run `pio run` first to build the AVR firmware and create `.pio`. Host tests do not replace a hardware test with the actual sensors and synthesizer.

## Build

Open the repository root in Visual Studio Code with the PlatformIO IDE extension installed, then run **PlatformIO: Build**.

Alternatively, from a PlatformIO terminal in the repository root, run:

```sh
pio run
```

The `platformio.ini` file targets the Arduino Mini ATmega168 and declares the LiquidCrystal dependency. PlatformIO installs the required build tools and library automatically. The compiled firmware is written to `.pio/build/miniatmega168/firmware.hex`.

On Windows, if PlatformIO is installed in its default location but `pio` is not on your PATH, use PowerShell:

```powershell
& "$env:USERPROFILE/.platformio/penv/Scripts/platformio.exe" run
```

## Technical overview

The controller reads an optical breath sensor, a soft potentiometer, and a five-way joystick. It maps the breath sensor reading to a 7-bit value from 0 to 127 (128 levels), which controls MIDI volume (Control Change 7). CC7 rises linearly from 1 at the attack threshold to 127 at 800 ADC counts above zero, subject to the configured CC7 minimum. During sustained notes a first-order low-pass filter with a 60 ms time constant smooths CC7, sending each change of the rounded output. A raw reading at least 100 ADC counts above the current zero triggers a Note On for the selected root note and chord; before that, the controller sends Note Off for the exact notes previously transmitted, on their original MIDI channel. During sustained breath, each change of root or chord immediately releases the sounding notes and plays the new selection. On the first tap and each automatic repeat, CC7 starts at zero and the volume filter brings it back to the current breath level. Chord tones below MIDI note 0 or above 127 are omitted. When the raw reading falls to 50 ADC counts above the current zero or lower, the controller immediately sends the configured CC7 minimum followed by Note Off for all active notes on their original channel, without a fade or delay. The soft potentiometer controls pitch bend, while the joystick selects the root note and chord and provides access to the MIDI channel, pitch-bend range, and message resolution settings. MIDI data is sent over the serial port at 31,250 baud to an external synthesizer. An 8x2 LCD with a parallel interface displays breath level, pitch bend, and setup information.

### Power-on calibration

At startup, the controller displays `CAL 5s` and takes breath-sensor readings at 10 ms intervals for five seconds, while displaying `NO BLOW`. It averages these readings and stores the result as the zero-pressure offset. Keep the mouthpiece unblown during calibration so the offset represents the sensor's resting level. Subsequent readings are measured relative to this baseline, then mapped and clamped to the 0-127 breath level. This is a one-point zero calibration, not a multi-point calibration. Opening the setup menu preserves this baseline, so entering setup while blowing cannot recalibrate the resting pressure incorrectly. The soft potentiometer is not zero-calibrated at startup; its touch position is tracked when it is first touched.

```mermaid
flowchart LR
    subgraph INPUTS["INPUTS"]
        direction TB
        BREATH["Optical breath sensor"]
        PITCH["Soft potentiometer"]
        JOY["Five-way joystick"]
    end

    subgraph MCU["ARDUINO MINI - ATmega168"]
        direction TB
        ZERO["Power-on zero calibration<br/>Store resting breath reading"]
        PROCESS["Read and process inputs<br/>Breath level: 0-127"]
    end

    MIDI["MIDI serial<br/>31,250 baud"]
    SYNTH["External synthesizer"]
    LCD["8x2 character LCD"]

    BREATH -->|5 s sample average| ZERO
    ZERO -->|baseline offset| PROCESS
    BREATH -->|live analog readings| PROCESS
    PITCH -->|analog| PROCESS
    JOY -->|digital and analog| PROCESS
    PROCESS -->|CC 7, Note On/Off, Pitch Bend| MIDI
    MIDI --> SYNTH
    PROCESS -->|status and levels| LCD

    classDef input fill:#eaf4ff,stroke:#3b82b7,stroke-width:2px,color:#17324d
    classDef controller fill:#eef7ed,stroke:#5b8f52,stroke-width:2px,color:#203b1d
    classDef output fill:#fff3df,stroke:#c58a2b,stroke-width:2px,color:#4a3513
    class BREATH,PITCH,JOY input
    class ZERO,PROCESS controller
    class MIDI,SYNTH,LCD output
```

*Schematics*

<p align="center">
<img width="800" src="doc/assets/images/schematics.jpg">
</p>
