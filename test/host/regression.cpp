/*
   Midi Wind Shell
   Author: Sandro Grassia (info@lillasampler.it)
*/

#include "Arduino.h"
#include <cassert>
#include <iostream>

int analog_inputs[16] = {}, digital_inputs[16] = {};
unsigned long fake_time = 0;
SerialMock Serial;
#include "../../src/main.cpp"

bool message(int status, int first, int second)
{
    assert(Serial.bytes.size() % 3 == 0);
    for (size_t i = 0; i < Serial.bytes.size(); i += 3)
    {
        if (Serial.bytes[i] == status && Serial.bytes[i + 1] == first && Serial.bytes[i + 2] == second)
        {
            return true;
        }
    }
    return false;
}
void tick(unsigned long ms = 1)
{
    fake_time += ms;
    loop();
}
void center(bool pressed)
{
    analog_inputs[central_pin] = pressed ? 0 : 1023;
    tick();
    tick(31);
}
int main()
{
    std::fill(digital_inputs, digital_inputs + 16, HIGH);
    analog_inputs[central_pin] = 1023;
    setup();
    assert(pitch_range == 48 && midi == 0 && pitch_bits == 14 && cc7_min == 0 && culisse_down);
    assert(message(224, 0, 64));
    Serial.bytes.clear();

    // The tuning display uses C3 for middle C, with octave changes at C.
    const char *names[] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    int octave = -2;
    for (int pitch = 0; pitch < 128; ++pitch)
    {
        nota = pitch;
        Show_page(4);
        std::string expected = names[pitch % 12] + std::to_string(octave);
        expected.resize(8, ' ');
        assert(lcd.rows[1] == expected);
        if (pitch % 12 == 11)
        {
            ++octave;
        }
    }
    nota = 61;
    cluster = 1;
    Show_page(5);
    assert(lcd.rows[0] == "C#+D    ");
    cluster = 14;
    Show_page(5);
    assert(lcd.rows[0] == "C#maj   " && lcd.rows[1] == "/F      ");
    cluster = storm_2;
    Show_page(5);
    assert(lcd.rows[1] == "C#      ");
    nota = 60;
    cluster = 0;
    Show_page(6);

    // Root changes immediately, then every 500 ms in either direction.
    for (int pin : {up_pin, down_pin})
    {
        const int start = nota;
        const int step = pin == up_pin ? 1 : -1;
        digital_inputs[pin] = LOW;
        tick();
        assert(nota == start + step);
        tick(499);
        assert(nota == start + step);
        tick();
        assert(nota == start + 2 * step);
        tick(500);
        assert(nota == start + 3 * step);
        digital_inputs[pin] = HIGH;
        tick();
    }

    // STORM 0 sits immediately left of the single note.
    digital_inputs[left_pin] = LOW;
    tick();
    assert(cluster == storm_0 && active_notes.count == 0);
    digital_inputs[left_pin] = HIGH;
    tick();
    for (int pressure : {100, 800})
    {
        analog_inputs[vol_pin] = pressure;
        tick(601);
        const int first_note = active_notes.notes[0];
        const int first_duration = storm_duration_ms;
        bool different_note = false;
        bool different_duration = false;
        for (int i = 0; i < 50; ++i)
        {
            const uint8_t previous = active_notes.notes[0];
            assert(previous >= 56 && previous <= 64);
            assert(pressure == 100 ? storm_duration_ms >= 360 && storm_duration_ms <= 600 : storm_duration_ms >= 36 && storm_duration_ms <= 60);
            different_note |= previous != first_note;
            different_duration |= storm_duration_ms != first_duration;
            Serial.bytes.clear();
            tick(storm_duration_ms - 1);
            assert(!message(128, previous, 0));
            Serial.bytes.clear();
            tick();
            assert(active_notes.count == 1);
            assert((Serial.bytes == std::vector<uint8_t>{128, previous, 0, 144, active_notes.notes[0], 127}));
        }
        assert(different_note && different_duration);
    }
    // Enter both wider modes while blowing, including joystick auto-repeat.
    digital_inputs[left_pin] = LOW;
    for (int mode : {storm_1, storm_2, storm_2})
    {
        const uint8_t previous = active_notes.notes[0];
        Serial.bytes.clear();
        tick(1001);
        assert(cluster == mode && active_notes.count == 1 && message(128, previous, 0));
        assert(message(144, active_notes.notes[0], 127));
    }
    digital_inputs[left_pin] = HIGH;
    tick();
    for (int mode : {storm_2, storm_1, storm_0})
    {
        assert(cluster == mode);
        for (int root : {0, 60, 127})
        {
            nota = root;
            bool seen[128] = {};
            for (int i = 0; i < 1024; ++i)
            {
                Serial.bytes.clear();
                tick(601);
                assert(active_notes.count == 1 && active_notes.notes[0] <= 127);
                seen[active_notes.notes[0]] = true;
            }
            for (int pitch = 0; pitch < 128; ++pitch)
            {
                const int delta = pitch - root;
                const bool allowed = abs(delta) <= 4 || (mode != storm_0 && abs(delta + 12) <= 4) || (mode == storm_2 && abs(delta - 12) <= 4);
                assert(seen[pitch] == allowed);
            }
        }
        nota = 60;
        if (mode != storm_0)
        {
            digital_inputs[right_pin] = LOW;
            tick();
            digital_inputs[right_pin] = HIGH;
            tick();
        }
    }
    const uint8_t last_storm = active_notes.notes[0];
    Serial.bytes.clear();
    analog_inputs[vol_pin] = 0;
    tick(601);
    assert(message(128, last_storm, 0) && active_notes.count == 0);
    analog_inputs[vol_pin] = 100;
    tick();
    const uint8_t resumed = active_notes.notes[0];
    digital_inputs[right_pin] = LOW;
    Serial.bytes.clear();
    tick();
    assert(cluster == 0 && message(128, resumed, 0) && message(144, 60, 127));
    digital_inputs[right_pin] = HIGH;
    analog_inputs[vol_pin] = 0;
    tick();
    Serial.bytes.clear();

    analog_inputs[vol_pin] = 550;
    center(true);
    center(false);
    assert(menu == 0 && vol_value_offset == 550 && active_notes.count == 0);
    analog_inputs[vol_pin] = 649;
    tick();
    assert(wind_state == 0);
    Serial.bytes.clear();
    analog_inputs[vol_pin] = 650;
    tick();
    assert((Serial.bytes == std::vector<uint8_t>{176, 7, 1, 144, 60, 127}));
    assert(wind_state == 1);
    Serial.bytes.clear();
    analog_inputs[vol_pin] = 678; // five CC7 steps above the attack volume
    tick(5);
    assert(last_cc7 == 1);
    tick(5);
    assert(message(176, 7, 2));
    for (int i = 0; i < 80; ++i)
    {
        tick(5);
    }
    assert(last_cc7 == 6);
    analog_inputs[vol_pin] = 600;
    tick();
    assert(wind_state == 0);
    analog_inputs[vol_pin] = 0;
    center(true);
    center(false);
    Serial.bytes.clear();

    // Both taps and automatic repeats restart the volume envelope.
    analog_inputs[vol_pin] = 100;
    tick();
    assert(message(144, 60, 127));
    for (int i = 0; i < 2; ++i)
    {
        Serial.bytes.clear();
        digital_inputs[up_pin] = LOW;
        tick();
        assert((Serial.bytes == std::vector<uint8_t>{128, static_cast<uint8_t>(60 + i), 0, 176, 7, 0, 144, static_cast<uint8_t>(61 + i), 127}));
        digital_inputs[up_pin] = HIGH;
        tick();
    }
    Serial.bytes.clear();
    digital_inputs[right_pin] = LOW;
    tick();
    assert((Serial.bytes == std::vector<uint8_t>{128, 62, 0, 176, 7, 0, 144, 62, 127, 144, 63, 127}));
    Serial.bytes.clear();
    tick(499);
    assert((Serial.bytes == std::vector<uint8_t>{176, 7, 1}));
    Serial.bytes.clear();
    tick(1);
    assert((Serial.bytes == std::vector<uint8_t>{128, 62, 0, 128, 63, 0, 176, 7, 0, 144, 62, 127, 144, 64, 127}));
    analog_inputs[vol_pin] = 800;
    tick(5);
    assert(last_cc7 == 7); // first 5 ms of the softer automatic attack
    analog_inputs[vol_pin] = 100;
    digital_inputs[right_pin] = HIGH;
    tick();
    digital_inputs[left_pin] = LOW;
    tick();
    tick(499);
    assert(cluster == 1);
    tick();
    assert(cluster == 0);
    tick(500);
    assert(cluster == storm_0);
    digital_inputs[left_pin] = HIGH;
    tick();
    digital_inputs[right_pin] = LOW;
    tick();
    digital_inputs[right_pin] = HIGH;
    tick();
    assert(cluster == 0);
    Serial.bytes.clear();
    analog_inputs[vol_pin] = 0;
    tick();
    analog_inputs[vol_pin] = 100;
    tick();
    assert(message(128, 62, 0));
    assert(message(144, 62, 127));
    assert(!message(128, 61, 0));

    // Breath end bypasses the volume deadband and immediately closes the note.
    analog_inputs[vol_pin] = 51;
    tick();
    assert(wind_state == 1 && active_notes.count == 1);
    vol_value_0 = 4;
    analog_inputs[vol_pin] = 50;
    Serial.bytes.clear();
    tick();
    assert((Serial.bytes == std::vector<uint8_t>{176, 7, 0, 128, 62, 0}));
    assert(wind_state == 0 && active_notes.count == 0);
    Serial.bytes.clear();
    tick(200);
    assert(Serial.bytes.empty());

    // All chord tones close on the same loop; a new breath starts immediately.
    nota = 60;
    cluster = 31;
    analog_inputs[vol_pin] = 800;
    tick();
    assert(active_notes.count == 4);
    analog_inputs[vol_pin] = 0;
    Serial.bytes.clear();
    tick();
    assert(Serial.bytes.size() == 15);
    assert(Serial.bytes[0] == 176 && Serial.bytes[1] == 7 && Serial.bytes[2] == 0);
    for (int n : {60, 64, 67, 70})
    {
        assert(message(128, n, 0));
    }
    assert(active_notes.count == 0);
    analog_inputs[vol_pin] = 100;
    Serial.bytes.clear();
    tick();
    assert(message(144, 60, 127));
    assert(!message(128, 60, 0));
    assert(active_notes.count == 4 && wind_state == 1);
    Serial.bytes.clear();
    tick(100);
    assert(!message(128, 60, 0));
    All_notes_off();

    // Note Off uses exact chord snapshot and original channel.
    Note_off();
    nota = 60;
    cluster = 31;
    midi = 2;
    Note_on();
    nota = 90;
    cluster = 64;
    midi = 3;
    Serial.bytes.clear();
    Note_off();
    for (int n : {60, 64, 67, 70})
    {
        assert(message(130, n, 0));
    }
    assert(Serial.bytes.size() == 12);
    Note_off();
    assert(Serial.bytes.size() == 12);

    // Major triad inversions keep the played root and lower the other degrees.
    midi = 0;
    nota = 60;
    cluster = 14;
    Serial.bytes.clear();
    Note_on();
    assert((Serial.bytes == std::vector<uint8_t>{144, 60, 127, 144, 52, 127, 144, 55, 127}));
    Note_off();
    cluster = 15;
    Serial.bytes.clear();
    Note_on();
    assert((Serial.bytes == std::vector<uint8_t>{144, 60, 127, 144, 64, 127, 144, 55, 127}));
    Note_off();
    // Low and high boundaries omit only tones beyond the MIDI range.
    cluster = 14;
    nota = 4;
    Serial.bytes.clear();
    Note_on();
    assert((Serial.bytes == std::vector<uint8_t>{144, 4, 127}));
    Note_off();
    cluster = 31;
    nota = 120;
    Serial.bytes.clear();
    Note_on();
    assert((Serial.bytes == std::vector<uint8_t>{144, 120, 127, 144, 124, 127, 144, 127, 127}));
    Note_off();

    // Every selectable chord at every root produces valid matched MIDI notes.
    for (int root = 0; root < 128; ++root)
    {
        for (int c = 0; c < chord_count; ++c)
        {
            nota = root;
            cluster = c;
            Serial.bytes.clear();
            Note_on();
            const size_t count = active_notes.count;
            assert(count >= 1 && count <= 4);
            assert(message(144 + midi, root, 127));
            for (size_t i = 0; i < count; ++i)
            {
                for (size_t j = i + 1; j < count; ++j)
                {
                    assert(active_notes.notes[i] != active_notes.notes[j]);
                }
            }
            Note_off();
            assert(Serial.bytes.size() == count * 6);
            for (size_t i = 0; i < count; ++i)
            {
                assert(Serial.bytes[i * 3 + 1] <= 127);
                assert(Serial.bytes[i * 3 + 1] == Serial.bytes[(count + i) * 3 + 1]);
            }
        }
    }

    // Menu stops playback, holding center does not exit, baseline stays intact.
    nota = 60;
    cluster = 0;
    midi = 0;
    analog_inputs[vol_pin] = 100;
    tick();
    center(true);
    tick(1000);
    assert(menu == 1 && wind_state == 0 && active_notes.count == 0);
    tick(1500);
    assert(menu == 1 && vol_value_offset == 0);
    center(false);
    digital_inputs[down_pin] = LOW;
    tick(1001);
    digital_inputs[down_pin] = HIGH;
    assert(menu == 2);
    digital_inputs[right_pin] = LOW;
    Serial.bytes.clear();
    tick(1001);
    digital_inputs[right_pin] = HIGH;
    assert(midi == 1);
    assert(message(177, 6, pitch_range / 2));
    assert(message(225, 0, 64));
    // Going back in menu must not execute a performance loop.
    digital_inputs[up_pin] = LOW;
    tick(1001);
    digital_inputs[up_pin] = HIGH;
    assert(menu == 1 && active_notes.count == 0);
    center(true);
    assert(menu == 0 && pitch_value_10bit == 512);
    Serial.bytes.clear();
    tick();
    assert(message(145, 60, 127));
    assert(active_notes.count == 1 && wind_state == 1);
    All_notes_off();
    assert(active_notes.count == 0 && wind_state == 0 && vol_value_0 == 0);
    // Fourth menu item: navigation, single steps and both bounds.
    center(false);
    center(true);
    tick(1000);
    center(false);
    digital_inputs[down_pin] = LOW;
    tick(1001);
    tick(1001);
    tick(1001);
    digital_inputs[down_pin] = HIGH;
    assert(menu == 4);
    digital_inputs[left_pin] = LOW;
    tick(1001);
    assert(cc7_min == 0);
    digital_inputs[left_pin] = HIGH;
    digital_inputs[right_pin] = LOW;
    tick(1001);
    assert(cc7_min == 1);
    cc7_min = 126;
    tick(1001);
    tick(1001);
    assert(cc7_min == 127);
    digital_inputs[right_pin] = HIGH;
    digital_inputs[left_pin] = LOW;
    tick(1001);
    assert(cc7_min == 126);
    digital_inputs[left_pin] = HIGH;
    cc7_min = 20;
    center(true);
    assert(menu == 0);

    // Low breath still triggers notes; breath end sends the floor before Note Off.
    Serial.bytes.clear();
    analog_inputs[vol_pin] = 100;
    tick();
    assert(message(177, 7, 20) && message(145, 60, 127));
    analog_inputs[vol_pin] = 800;
    tick();
    analog_inputs[vol_pin] = 0;
    Serial.bytes.clear();
    tick();
    assert((Serial.bytes == std::vector<uint8_t>{177, 7, 20, 129, 60, 0}));
    assert(wind_state == 0 && active_notes.count == 0);

    // Every channel honors the floor; other controllers and note velocities do not.
    for (int channel = 0; channel < 16; ++channel)
    {
        Serial.bytes.clear();
        Midi(176 + channel, 7, 0);
        Midi(176 + channel, 6, 0);
        Midi(128 + channel, 60, 0);
        assert(message(176 + channel, 7, 20));
        assert(message(176 + channel, 6, 0));
        assert(message(128 + channel, 60, 0));
    }
    // The pitch bar remains visible throughout the entire ADC range.
    for (int value = 0; value <= 1023; ++value)
    {
        pitch_value_10bit = value;
        lcd.bar_pixels = 0;
        Pitch_bar();
        assert(lcd.bar_pixels >= 1 && lcd.bar_pixels <= 39);
    }
    Reset_pitch();
    analog_inputs[pitch_pin] = 500;
    tick();
    analog_inputs[pitch_pin] = 510;
    Serial.bytes.clear();
    tick();
    assert(pitch_value_10bit == 502 && message(225, 96, 62));
    analog_inputs[pitch_pin] = 490;
    tick();
    assert(pitch_value_10bit == 522);
    analog_inputs[pitch_pin] = 0;
    tick();
    assert(pitch_sensor_status == 0 && pitch_value_10bit == 522);

    // Recalibrate only after five full seconds of stable near-zero pressure.
    wind_zero_tracking = false;
    analog_inputs[vol_pin] = 12;
    tick();
    tick(4999);
    assert(vol_value_offset == 0);
    Serial.bytes.clear();
    tick();
    assert(vol_value_offset == 12 && vol_value == 0);
    for (int note = 0; note < 128; ++note)
    {
        assert(message(129, note, 0));
    }

    // Accept bounded sensor noise and negative drift relative to the baseline.
    analog_inputs[vol_pin] = 4;
    tick();
    analog_inputs[vol_pin] = 6;
    tick(2500);
    analog_inputs[vol_pin] = 5;
    tick(2500);
    assert(vol_value_offset == 5);

    // Motion or leaving the near-zero band restarts the full interval.
    analog_inputs[vol_pin] = 10;
    tick();
    tick(4000);
    analog_inputs[vol_pin] = 13;
    tick();
    tick(1000);
    assert(vol_value_offset == 5);
    analog_inputs[vol_pin] = 100;
    tick(6000);
    assert(vol_value_offset == 5);
    analog_inputs[vol_pin] = 13;
    tick();
    tick(4999);
    assert(vol_value_offset == 5);
    tick();
    assert(vol_value_offset == 13 && vol_value == 0 && active_notes.count == 0);

    // Time spent in setup cannot count as stable pressure observation.
    analog_inputs[vol_pin] = 18;
    tick();
    menu = 1;
    tick(6000);
    menu = 0;
    tick();
    assert(vol_value_offset == 13);
    tick(5000);
    assert(vol_value_offset == 18);

    // Fifth menu item, both directions, upper navigation bound and save on exit.
    center(false);
    center(true);
    tick(1000);
    center(false);
    digital_inputs[down_pin] = LOW;
    for (int i = 0; i < 5; ++i)
    {
        tick(1001);
    }
    digital_inputs[down_pin] = HIGH;
    assert(menu == 5);
    digital_inputs[left_pin] = LOW;
    tick(1001);
    digital_inputs[left_pin] = HIGH;
    assert(!culisse_down);
    digital_inputs[right_pin] = LOW;
    tick(1001);
    digital_inputs[right_pin] = HIGH;
    assert(culisse_down);
    digital_inputs[left_pin] = LOW;
    tick(1001);
    digital_inputs[left_pin] = HIGH;
    pitch_range = 120;
    midi = 15;
    pitch_bits = 7;
    cc7_min = 127;
    center(true);
    assert(menu == 0);
    const unsigned int saved_writes = EEPROM.writes;
    Save_settings();
    assert(EEPROM.writes == saved_writes);
    pitch_range = 48;
    midi = 0;
    pitch_bits = 14;
    cc7_min = 0;
    culisse_down = true;
    setup();
    assert(pitch_range == 120 && midi == 15 && pitch_bits == 7 && cc7_min == 127 && !culisse_down);
    analog_inputs[pitch_pin] = 500;
    tick();
    analog_inputs[pitch_pin] = 510;
    Serial.bytes.clear();
    tick();
    assert(pitch_value_10bit == 522 && message(239, 0, 65));
    analog_inputs[pitch_pin] = 490;
    tick();
    assert(pitch_value_10bit == 502);

    // Corrupt or interrupted EEPROM saves must leave the runtime defaults intact.
    EEPROM.bytes[7] ^= 1;
    pitch_range = 48;
    Load_settings();
    assert(pitch_range == 48);
    Save_settings();
    EEPROM.bytes[0] = 0;
    midi = 0;
    Load_settings();
    assert(midi == 0);
    std::cout << "PASS: note tracking, release, reattack, all root/chord combinations, five-item menu, CC7 minimum, culisse, EEPROM persistence, pitch visibility, automatic pressure zero and Note Off\n";
}
