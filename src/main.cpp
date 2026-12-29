/*
   Midi Wind Shell
   Author: Sandro Grassia (info@lillasampler.it)
*/

/*
E-SHELL DUE
Data: 27/11/2026

Hardware: ARDUINO MINI
Processor: ATmega168
Display: HITACHI HD44780 8x2
Aspetto:
        no wind
        |||
Comandi: Sensore soffio (WIND), sensore Soft Pot (per Pitch Bend), Joystick 5 vie
*/

#include "Constants.h"
#include <Arduino.h>
#include <LiquidCrystal.h>
#include <EEPROM.h>

// Release
#include "config.h"

// State
enum state_names
{
    RUN,
    UP,
    DOWN,
    RIGHT,
    LEFT,
    HOLD_SELECTION
};
state_names shell_state = RUN;

// Soft potentiometer (Pitch bend)
constexpr int pitch_pin = 5;      // pitch (analog)
int pitch_value_10bit = 512;      // pitch Bend
int pitch_value_10bit_base = 512; // pitch Bend precedente
uint16_t pitch_range = 48;        // estensione totale in semitoni, deve essere pari
uint16_t pitch_bits = 14;         // bit del messaggio Pitch Bend
bool culisse_down = true; // DOWN: rising soft-pot ADC lowers pitch; UP: rising ADC raises pitch
int pitch_sensor_value = 0;       // 0 <= pitch_sensor_value <= 1023 - valore di tensione rilevato sul sensore soft-touch
int pitch_sensor_value_base = 0;
int pitch_sensor_value_0 = 0; // valore di tensione iniziale rilevato sul sensore soft-touch
int pitch_sensor_status = 0;  // stato del sensore soft-touch: premuto=1, non premuto=0
uint8_t msb = 0;              // byte MSB del Pitch_bend
uint8_t lsb = 0;              // byte LSB del Pitch_bend

// Wind sensor (volume)
constexpr int vol_pin = 4;     // volume (analog)
constexpr int wind_attack_adc = 100;
constexpr int vol_upthr = 800; // soglia superiore del valore in ingresso del volume che da vol=127
int wind_state = 0; // 0: idle, 1: blowing
int vol_value = 0;
int vol_value_0 = 0;
constexpr unsigned long volume_sample_ms = 5;
constexpr long volume_filter_ms = 60;
constexpr long repeat_attack_ms = 90;
bool repeat_attack_active = false;
unsigned long repeat_attack_started = 0;
unsigned long volume_sample_time = 0;
int volume_filtered_q7 = 0;
int vol_value_offset = 0; // offset del sensore di pressione
constexpr int wind_zero_threshold = 18; // ADC counts relative to the current zero, below note attack
constexpr int wind_zero_tolerance = 2; // maximum ADC spread during the stable interval
constexpr unsigned long wind_zero_duration_ms = 5000;
bool wind_zero_tracking = false;
unsigned long wind_zero_started = 0;
int wind_zero_min = 0;
int wind_zero_max = 0;
uint8_t cc7_min = 0; // minimum transmitted volume, adjustable in setup
// Note_off releases the exact pitches and channel recorded by Note_on.
struct ActiveNotes
{
    uint8_t notes[4];
    uint8_t count;
    uint8_t channel;
} active_notes = {};
bool pitch_reset_pending = false;
int wind_raw = 0;
int displayed_volume = -1;
bool showing_zero = false;
unsigned long zero_shown_at = 0;
uint8_t last_cc7 = 0;

// Joystick (setup)
constexpr int soglia = 200;    // soglia analogica per valore HIGH
constexpr int up_pin = 9;      // pulsante Up (digital)
constexpr int down_pin = 10;   // pulsante Down (digital)
constexpr int right_pin = 11;  // pulsante Left (digital)
constexpr int left_pin = 12;   // pulsante Right (digital)
constexpr int central_pin = 0; // pulsante Center (analog)
uint8_t midi = 0;              // canale midi iniziale (0 == canale 1)
uint8_t menu = 0;              // menu' attivo (0 == nessun menu' attivo)

// Note-Cluster
uint8_t nota = 60;                 // nota base (C3 == 60)
char note_nomi[] = "CcDdEFfGgAaB"; // nome delle Note
constexpr int storm_0 = -1;
constexpr int storm_1 = -2;
constexpr int storm_2 = -3;
int cluster = 0; // negative selections are STORM modes
unsigned long storm_started = 0;
uint16_t storm_duration_ms = 0;

// Display
// RS=8, R/W=7, E=6, DB-4=5, DB-5=4, DB-6=3, DB-7=2
LiquidCrystal lcd(8, 7, 6, 5, 4, 3, 2);

unsigned long selection_released = 0;
unsigned long repeat_started = 0;
bool center_raw = false;
bool center_stable = false;
unsigned long center_changed = 0;
unsigned long menu_repeat = 0;
constexpr unsigned long menu_step_ms = 1000;
constexpr unsigned long joystick_step_ms = 500;
bool center_gesture_pending = false;
unsigned long center_pressed_at = 0;

// Functions
void Midi(uint8_t cmd, uint8_t data1, uint8_t data2, bool apply_volume_floor = true);
void Note_on(void);
void Note_off(void);
void Reset_pitch(void);
bool Process_menu(void);
void All_notes_off(void);
void Pitch_bend(uint16_t value_10bit); // comando pitch bend
void Show_page(int page);

void Print_note_name(int pitch)
{
    const char name = note_nomi[pitch % 12];
    if (name >= 'a')
    {
        lcd.print(static_cast<char>(name - 'a' + 'A'));
        lcd.print('#');
    }
    else
    {
        lcd.print(name);
    }
}

// visualizzazioni
void Midi_pitch_range(int semitones);  // comando pitch bend range
void Pitch_bar(void);
void Bar(int value, int row);
void Load_settings(void);
void Save_settings(void);

void setup()
{
    Load_settings();
    // Setup display
    lcd.begin(8, 2);

    // Show version
    Show_page(1); // E-Shell versione

    lcd.createChar(1, char_10000);
    lcd.createChar(2, char_11000);
    lcd.createChar(3, char_11100);
    lcd.createChar(4, char_11110);
    lcd.createChar(5, char_11111);

    // Setup MIDI baud rate
    Serial.begin(31250);

    // Monitor/test
    // Serial.begin(9600);

    // Digital inputs
    pinMode(9, INPUT);
    digitalWrite(9, HIGH);
    pinMode(10, INPUT);
    digitalWrite(10, HIGH);
    pinMode(11, INPUT);
    digitalWrite(11, HIGH);
    pinMode(12, INPUT);
    digitalWrite(12, HIGH);
    pinMode(13, OUTPUT);

    // Calibrate wind sensor offset from readings taken over five seconds.
    constexpr unsigned long wind_calibration_duration_ms = 5000;
    uint32_t wind_calibration_sum = 0;
    uint16_t wind_calibration_samples = 0;
    const unsigned long wind_calibration_start = millis();

    lcd.clear();
    lcd.print("CAL 5s");
    lcd.setCursor(0, 1);
    lcd.print("NO BLOW");

    while (millis() - wind_calibration_start < wind_calibration_duration_ms)
    {
        wind_calibration_sum += analogRead(vol_pin);
        ++wind_calibration_samples;
        delay(10);
    }

    vol_value_offset = wind_calibration_sum / wind_calibration_samples;
    wind_raw = vol_value_offset;
    showing_zero = true;
    zero_shown_at = millis();

    // Setup pitch bend range
    Midi_pitch_range(pitch_range / 2); // pitch_range/2 indica il numero di semitoni +/- per un'estensione totale pari a pitch_range

    // Set volume = 0
    Midi(176 + midi, 7, 0);

    Reset_pitch();

    // Stop synth
    All_notes_off();

    Show_page(6); // visualizza note off, volume e pitch bend
}

// *************************************************************** LOOP ****************************************************************

void loop()
{
    if (Process_menu())
    {
        wind_zero_tracking = false;
        return;
    }

    if (showing_zero && millis() - zero_shown_at >= 2000UL)
    {
        showing_zero = false;
        if (shell_state == RUN)
        {
            Show_page(7);
        }
    }

    if (shell_state == HOLD_SELECTION && millis() - selection_released >= 3000UL)
    {
        shell_state = RUN;
        Show_page(6);
    }

    // Soft potentiometer (Pitch)
    pitch_sensor_value = analogRead(pitch_pin);

    switch (pitch_sensor_status)
    {
    case 0: // no touch
        if (pitch_sensor_value > 2) // sensore impegnato
        {
            pitch_sensor_status = 1;
            pitch_sensor_value_base = pitch_sensor_value;
            pitch_sensor_value_0 = pitch_sensor_value;
            pitch_value_10bit_base = pitch_value_10bit;
        }
        break;

    case 1: // touched
        if (pitch_sensor_value <= 2 || abs(pitch_sensor_value - pitch_sensor_value_0) > 20)
        {
            pitch_sensor_status = 0;
        }
        else if (abs(pitch_sensor_value - pitch_sensor_value_0) >= 2 && abs(pitch_sensor_value - pitch_sensor_value_0) <= 20) // verifica se la variazione di pitch_sensor_value e' valida
        {
            const int pitch_delta = pitch_sensor_value - pitch_sensor_value_base;
            pitch_value_10bit = constrain(pitch_value_10bit_base + (culisse_down ? -pitch_delta : pitch_delta), 0, 1023);
            pitch_sensor_value_0 = pitch_sensor_value;

            Pitch_bend(pitch_value_10bit);
            if (shell_state == RUN)
            {
                Show_page(8); // visualizza pitch bend in semitoni
            }
        }
        break;
    }

    // Wind sensor (volume)
    wind_raw = analogRead(vol_pin);
    const unsigned long wind_now = millis();
    if (abs(wind_raw - vol_value_offset) > wind_zero_threshold)
    {
        wind_zero_tracking = false;
    }
    else
    {
        if (!wind_zero_tracking || wind_raw < wind_zero_max - wind_zero_tolerance || wind_raw > wind_zero_min + wind_zero_tolerance)
        {
            wind_zero_tracking = true;
            wind_zero_started = wind_now;
            wind_zero_min = wind_raw;
            wind_zero_max = wind_raw;
        }
        else
        {
            wind_zero_min = min(wind_zero_min, wind_raw);
            wind_zero_max = max(wind_zero_max, wind_raw);
            if (wind_now - wind_zero_started >= wind_zero_duration_ms)
            {
                vol_value_offset = (wind_zero_min + wind_zero_max) / 2;
                wind_zero_tracking = false;
                showing_zero = true;
                zero_shown_at = wind_now;
                displayed_volume = -1;
                All_notes_off();
            }
        }
    }
    const int breath_adc = wind_raw - vol_value_offset;
    vol_value = 0;
    if (wind_state == 1 || breath_adc >= wind_attack_adc)
    {
        vol_value = constrain(map(breath_adc, wind_attack_adc, vol_upthr, 1, 127), 1, 127);
    }

    // update display
    if (vol_value != displayed_volume && shell_state == RUN) // visualizza il valore del volume
    {
        Show_page(7); // visualizza volume
    }

    // Start notes when breath crosses the attack threshold.
    if (wind_state != 1 && breath_adc >= wind_attack_adc)
    {
        Note_off();
        if (pitch_reset_pending)
        {
            Reset_pitch();
            if (shell_state == RUN)
            {
                Show_page(8);
            }
        }
        Midi(176 + midi, 7, vol_value);
        vol_value_0 = vol_value;
        repeat_attack_active = false;
        volume_filtered_q7 = last_cc7 * 128;
        volume_sample_time = wind_now;
        Note_on();
        wind_state = 1;
    }
    else if (wind_state == 1)
    {
        if (wind_raw <= vol_value_offset + 50)
        {
            Midi(176 + active_notes.channel, 7, cc7_min);
            vol_value_0 = 0;
            Note_off();
            wind_state = 0;
        }
        else if (wind_now - volume_sample_time >= volume_sample_ms)
        {
            const long elapsed = min(wind_now - volume_sample_time, 1000UL);
            volume_sample_time = wind_now;
            const int target = max(vol_value, static_cast<int>(cc7_min));
            if (repeat_attack_active && wind_now - repeat_attack_started >= 3UL * repeat_attack_ms)
            {
                repeat_attack_active = false;
            }
            const long filter_ms = repeat_attack_active && target * 128 > volume_filtered_q7 ? repeat_attack_ms : volume_filter_ms;
            volume_filtered_q7 += (target * 128 - volume_filtered_q7) * elapsed / (filter_ms + elapsed);
            const int filtered_volume = (volume_filtered_q7 + 64) / 128;
            if (filtered_volume != last_cc7)
            {
                Midi(176 + midi, 7, filtered_volume, false);
                vol_value_0 = filtered_volume;
            }
        }
    }

    const uint8_t previous_root = nota;
    const int previous_chord = cluster;

    switch (shell_state)
    {
    case HOLD_SELECTION:
    case RUN:
        if (digitalRead(up_pin) == LOW)
        {
            shell_state = UP;
            repeat_started = millis();
            pitch_reset_pending = true;

            if (nota < 127)
            {
                ++nota;
            }
            Show_page(4); // visualizza intonazione
        }
        else if (digitalRead(down_pin) == LOW)
        {
            shell_state = DOWN;
            repeat_started = millis();
            pitch_reset_pending = true;

            if (nota > 0)
            {
                --nota;
            }
            Show_page(4); // visualizza intonazione
        }
        else if (digitalRead(right_pin) == LOW)
        {
            shell_state = RIGHT;
            repeat_started = millis();

            if (cluster < chord_count - 1)
            {
                ++cluster;
            }
            Show_page(5); // visualizza schema cluster
        }
        else if (digitalRead(left_pin) == LOW)
        {
            shell_state = LEFT;
            repeat_started = millis();

            if (cluster > storm_2)
            {
                --cluster;
            }
            Show_page(5); // visualizza schema cluster
        }
        break;

    case UP:
        if (digitalRead(up_pin) == LOW)
        {
            if (millis() - repeat_started >= joystick_step_ms)
            {
                repeat_started = millis();
                if (nota < 127)
                {
                    ++nota;
                    pitch_reset_pending = true;
                }
                Show_page(4); // visualizza intonazione
            }
        }
        else
        {
            shell_state = HOLD_SELECTION;
            selection_released = millis();
        }
        break;

    case DOWN:
        if (digitalRead(down_pin) == LOW)
        {
            if (millis() - repeat_started >= joystick_step_ms)
            {
                repeat_started = millis();
                if (nota > 0)
                {
                    --nota;
                    pitch_reset_pending = true;
                }
                Show_page(4); // visualizza intonazione
            }
        }
        else
        {
            shell_state = HOLD_SELECTION;
            selection_released = millis();
        }
        break;

    case RIGHT:
        if (digitalRead(right_pin) == LOW)
        {
            if (millis() - repeat_started >= joystick_step_ms)
            {
                repeat_started = millis();
                if (cluster < chord_count - 1)
                {
                    ++cluster;
                }
                Show_page(5); // visualizza schema cluster
            }
        }
        else
        {
            shell_state = HOLD_SELECTION;
            selection_released = millis();
        }
        break;

    case LEFT:
        if (digitalRead(left_pin) == LOW)
        {
            if (millis() - repeat_started >= joystick_step_ms)
            {
                repeat_started = millis();
                if (cluster > storm_2)
                {
                    --cluster;
                }
                Show_page(5); // visualizza schema cluster
            }
        }
        else
        {
            shell_state = HOLD_SELECTION;
            selection_released = millis();
        }
        break;
    }
    if (active_notes.count != 0 && (nota != previous_root || cluster != previous_chord))
    {
        Note_off();
        Midi(176 + midi, 7, 0, false);
        volume_filtered_q7 = 0;
        vol_value_0 = 0;
        volume_sample_time = millis();
        repeat_attack_started = volume_sample_time;
        repeat_attack_active = true;
        Note_on();
    }
    else if (cluster < 0 && active_notes.count != 0 && millis() - storm_started >= storm_duration_ms)
    {
        Note_on();
    }
}

void Note_on(void)
{
    Note_off();
    active_notes.channel = midi;
    if (cluster < 0)
    {
        storm_started = millis();
        if (storm_duration_ms == 0)
        {
            srand(static_cast<unsigned int>(storm_started));
        }
        // Nine pitches per band: center, then lower octave, then upper octave.
        const int choices = cluster == storm_0 ? 9 : cluster == storm_1 ? 18 : 27;
        int note;
        do
        {
            const int choice = rand() % choices;
            const int octave = choice < 9 ? 0 : choice < 18 ? -12 : 12;
            note = nota + octave + choice % 9 - 4;
        } while (note < 0 || note > 127);
        // Random duration at attack, scaled from 360-600 ms to 36-60 ms.
        const int duration = 360 + rand() % 241;
        storm_duration_ms = map(vol_value, 1, 127, duration, duration / 10);
        active_notes.notes[active_notes.count++] = note;
        Midi(144 + midi, note, 127);
        return;
    }
    active_notes.notes[active_notes.count++] = nota;
    Midi(144 + midi, nota, 127);
    for (uint8_t i = 0; i < chord[cluster].count - 1; ++i)
    {
        const int8_t interval = chord[cluster].intervals[i];
        const int note = nota + interval;
        if (note >= 0 && note <= 127)
        {
            active_notes.notes[active_notes.count++] = note;
            Midi(144 + midi, note, 127);
        }
    }
}

void Note_off(void)
{
    for (uint8_t i = 0; i < active_notes.count; ++i)
        Midi(128 + active_notes.channel, active_notes.notes[i], 0);
    active_notes.count = 0;
}

void All_notes_off(void)
{
    Note_off();
    for (int i = 0; i < 128; ++i)
        Midi(128 + midi, i, 0);
    Midi(176 + midi, 7, 0);
    wind_state = 0;
    vol_value = 0;
    vol_value_0 = 0;
}

void Reset_pitch(void)
{
    pitch_value_10bit = 512;
    pitch_value_10bit_base = 512;
    pitch_sensor_status = 0;
    pitch_reset_pending = false;
    Pitch_bend(512);
}

bool Process_menu(void)
{
    const unsigned long now = millis();
    const bool pressed = analogRead(central_pin) <= soglia;
    if (pressed != center_raw)
    {
        center_raw = pressed;
        center_changed = now;
    }
    if (center_stable != center_raw && now - center_changed >= 30)
    {
        center_stable = center_raw;
        if (center_stable && menu != 0)
        {
            Save_settings();
            menu = 0;
            Midi_pitch_range(pitch_range / 2);
            Reset_pitch();
            Midi(176 + midi, 7, 0);
            vol_value_0 = 0;
            wind_state = 0;
            shell_state = RUN;
            Show_page(6);
            return true;
        }
        if (center_stable)
        {
            center_gesture_pending = true;
            center_pressed_at = center_changed;
        }
        else if (center_gesture_pending)
        {
            center_gesture_pending = false;
            Note_off();
            Midi(176 + midi, 7, cc7_min);
            wind_state = 0;
            vol_value = 0;
            vol_value_0 = 0;
            wind_raw = analogRead(vol_pin);
            vol_value_offset = wind_raw;
            showing_zero = true;
            zero_shown_at = now;
            shell_state = RUN;
            Show_page(6);
            return true;
        }
    }
    if (center_gesture_pending && pressed && now - center_pressed_at >= menu_step_ms)
    {
        center_gesture_pending = false;
        All_notes_off();
        Reset_pitch();
        shell_state = RUN;
        menu = 1;
        menu_repeat = now;
        Show_page(11);
        return true;
    }
    if (menu == 0)
    {
        return false;
    }
    if (now - menu_repeat < menu_step_ms)
    {
        return true;
    }

    const uint8_t previous_menu = menu;
    bool changed = false;
    if (digitalRead(up_pin) == LOW)
    {
        if (menu > 1)
        {
            --menu;
        }
        changed = true;
    }
    else if (digitalRead(down_pin) == LOW)
    {
        if (menu < 5)
        {
            ++menu;
        }
        changed = true;
    }
    else if (digitalRead(left_pin) == LOW)
    {
        if (menu == 1 && pitch_range >= 24)
        {
            pitch_range -= 12;
        }
        if (menu == 2 && midi > 0)
        {
            --midi;
        }
        if (menu == 3)
        {
            pitch_bits = 7;
        }
        if (menu == 4 && cc7_min > 0)
        {
            --cc7_min;
        }
        if (menu == 5)
        {
            culisse_down = false;
        }
        changed = true;
    }
    else if (digitalRead(right_pin) == LOW)
    {
        if (menu == 1 && pitch_range <= 108)
        {
            pitch_range += 12;
        }
        if (menu == 2 && midi < 15)
        {
            ++midi;
        }
        if (menu == 3)
        {
            pitch_bits = 14;
        }
        if (menu == 4 && cc7_min < 127)
        {
            ++cc7_min;
        }
        if (menu == 5)
        {
            culisse_down = true;
        }
        changed = true;
    }
    if (changed)
    {
        menu_repeat = now;
        if (menu == previous_menu)
        {
            Midi_pitch_range(pitch_range / 2);
            Reset_pitch();
            Midi(176 + midi, 7, 0);
        }
        Show_page(menu == 1 ? 11 : menu == 2 ? 2 : menu == 3 ? 3 : menu == 4 ? 14 : 15);
    }
    return true;
}

// EEPROM record: marker, format version, range, channel, pitch bits, CC7 floor, direction, optional 10-bit wind zero (v2), checksum.
void Load_settings(void)
{
    uint8_t data[10];
    const uint8_t size = EEPROM.read(1) == 1 ? 8 : 10;
    uint8_t checksum = 0;
    for (uint8_t i = 0; i < size; ++i)
    {
        data[i] = EEPROM.read(i);
        checksum ^= data[i];
    }
    // EEPROM is external state: reject erased, incomplete or invalid records.
    if (data[0] != 0xA7 || (data[1] != 1 && data[1] != 2) || (data[1] == 2 && data[8] > 3) || checksum != 0 || data[2] < 12 || data[2] > 120 || data[2] % 12 != 0 || data[3] > 15 || (data[4] != 7 && data[4] != 14) || data[5] > 127 || data[6] > 1)
    {
        return;
    }
    pitch_range = data[2];
    midi = data[3];
    pitch_bits = data[4];
    cc7_min = data[5];
    culisse_down = data[6];
}

void Save_settings(void)
{
    uint8_t data[] = {0xA7, 1, static_cast<uint8_t>(pitch_range), midi, static_cast<uint8_t>(pitch_bits), cc7_min, static_cast<uint8_t>(culisse_down), 0};
    bool changed = false;
    for (uint8_t i = 0; i < sizeof(data) - 1; ++i)
    {
        data[7] ^= data[i];
    }
    for (uint8_t i = 0; i < sizeof(data); ++i)
    {
        changed |= EEPROM.read(i) != data[i];
    }
    if (changed)
    {
        EEPROM.update(0, 0); // invalidate until every setting has been written
        for (uint8_t i = 1; i < sizeof(data); ++i)
        {
            EEPROM.update(i, data[i]);
        }
        EEPROM.update(0, data[0]);
    }
}

void Pitch_bend(uint16_t value_10bit)
{
    msb = value_10bit >> 3;

    if (pitch_bits == 14)
    {
        lsb = value_10bit & 7;
        lsb = lsb << 4;
        Midi(224 + midi, lsb, msb); // comando Pitch bend 14 bit
    }
    else
    {
        Midi(224 + midi, 0, msb); // comando Pitch bend 7 bit
    }
}

// visualizzazioni
void Show_page(int page)
{
    switch (page)
    {
    case 1:
        lcd.clear();
        lcd.setCursor(0, 0); // (riga(dal basso verso l'alto), colonna (da sx a dx))
        lcd.print("E-SHELL");
        lcd.setCursor(0, 1);
        lcd.print(release);
        delay(1000);
        break;

    case 2: // canale MIDI
        lcd.clear();
        lcd.setCursor(0, 0); // (riga(dal basso verso l'alto), colonna (da sx a dx))
        lcd.print("midi ch.");
        lcd.setCursor(0, 1); // (riga(dal basso verso l'alto), colonna (da sx a dx))
        lcd.print(midi + 1);
        break;

    case 3: // numero di bit del messaggio pitch bend
        lcd.clear();
        lcd.setCursor(0, 0); // (riga(dal basso verso l'alto), colonna (da sx a dx))
        lcd.print("pitch b.");
        lcd.setCursor(0, 1); // (riga(dal basso verso l'alto), colonna (da sx a dx))
        if (pitch_bits == 7)
        {
            lcd.print("000 MSB");
        }
        else
        {
            lcd.print("LSB MSB");
        }
        break;

    case 4: // tuning
        lcd.clear();
        lcd.print("tune:");
        lcd.setCursor(0, 1); // (riga(dal basso verso l'alto), colonna (da sx a dx))
        Print_note_name(nota);
        lcd.print(nota / 12 - 2); // MIDI 60 = C3
        break;

    case 5:
    {
        static const char triad_suffix[][5] = {"maj", "m", "dim", "aug", "sus2", "sus4"};
        static const char seventh_sixth_suffix[][7] = {"7", "maj7", "m7", "mMaj7", "m7b5", "dim7", "6", "m6", "7sus4", "7b5"};
        lcd.clear();
        if (cluster < 0)
        {
            lcd.print("STORM ");
            lcd.print(storm_0 - cluster);
            lcd.setCursor(0, 1);
            Print_note_name(nota);
            break;
        }
        Print_note_name(nota);
        if (cluster > 0 && cluster <= 12)
        {
            lcd.print('+');
            Print_note_name(nota + cluster);
            if (cluster == 12)
            {
                lcd.print("8va");
            }
        }
        else if (cluster >= 13)
        {
            if (cluster < 31)
            {
                lcd.print(triad_suffix[(cluster - 13) / 3]);
            }
            else
            {
                lcd.print(seventh_sixth_suffix[(cluster - 31) / 4]);
            }
            int8_t bass = 0;
            for (uint8_t i = 0; i < chord[cluster].count - 1; ++i)
            {
                bass = min(bass, chord[cluster].intervals[i]);
            }
            if (bass < 0)
            {
                lcd.setCursor(0, 1);
                lcd.print('/');
                Print_note_name(nota + 12 + bass);
            }
        }
        break;
    }

    case 6: // volume e pitch bend
        lcd.clear();
        Show_page(7);
        Show_page(8);
        break;

    case 7:                  // variazione volume
        lcd.setCursor(0, 0); // (colonna, riga)
        Bar(vol_value * 40 / 127, 0);
        lcd.print("        ");
        displayed_volume = vol_value;
        break;

    case 8:                  // variazione pitch
        lcd.setCursor(0, 1); // (riga(dal basso verso l'alto), colonna (da sx a dx))
        Pitch_bar();
        lcd.print("        ");
        break;

    case 9: // inizio setup
        lcd.clear();
        lcd.print("setup");
        break;

    case 10: // fine setup
        lcd.clear();
        lcd.print("done");
        break;

    case 11: // estensione pitch bend
        lcd.clear();
        lcd.print("range:");
        lcd.setCursor(0, 1); // (riga(dal basso verso l'alto), colonna (da sx a dx))
        lcd.print(pitch_range / 12);
        lcd.setCursor(3, 1); // (riga(dal basso verso l'alto), colonna (da sx a dx))
        lcd.print("oct.");
        break;

    case 12:                 // notes off
        lcd.setCursor(0, 0); // (riga(dal basso verso l'alto), colonna (da sx a dx))
        lcd.print(" ");
        break;

    case 14: // minimum CC7
        lcd.clear();
        lcd.print("CC7 min");
        lcd.setCursor(0, 1);
        lcd.print(cc7_min);
        break;

    case 15: // soft-pot direction
        lcd.clear();
        lcd.print("culisse");
        lcd.setCursor(0, 1);
        lcd.print(culisse_down ? "DOWN" : "UP");
        break;

    case 13:                 // notes on
        lcd.setCursor(0, 0); // (riga(dal basso verso l'alto), colonna (da sx a dx))
        lcd.print("*");
        break;
    }
}

// Pitch bend range
void Midi_pitch_range(int semitones)
{
    Midi(176 + midi, 101, 0);
    Midi(176 + midi, 100, 0);
    Midi(176 + midi, 6, semitones); // PR indica il numero di semitoni +/- per un'estensione totale pari a 2PR
    Midi(176 + midi, 101, 127);
    Midi(176 + midi, 100, 127);
}

void Pitch_bar(void)
{
    int j = max(1, static_cast<int>(pitch_value_10bit * 0.039f)); // keep at least one visible pixel column
    Bar(j, 1);
}

void Midi(uint8_t cmd, uint8_t data1, uint8_t data2, bool apply_volume_floor)
{
    // Apply the volume floor to every CC7 path, including setup and release.
    if (apply_volume_floor && (cmd & 0xF0) == 0xB0 && data1 == 7 && data2 < cc7_min)
    {
        data2 = cc7_min;
    }
    if ((cmd & 0xF0) == 0xB0 && data1 == 7)
    {
        last_cc7 = data2;
    }
    Serial.write(cmd);   // Serial.print(cmd, BYTE);
    Serial.write(data1); // BYTE
    Serial.write(data2); // BYTE
}

void Bar(int value, int row)
{
    switch (value)
    {
    case 0:
        if (row == 0)
        {
            lcd.print(showing_zero ? "*RESET*" : "no wind");
        }
        else
        {
            lcd.print(" ");
        }
        break;
    case 1:
        lcd.write(1);
        break;
    case 2:
        lcd.write(2);
        break;
    case 3:
        lcd.write(3);
        break;
    case 4:
        lcd.write(4);
        break;
    case 5:
        lcd.write(5);
        break;
    case 6:
        lcd.write(5);
        lcd.write(1);
        break;
    case 7:
        lcd.write(5);
        lcd.write(2);
        break;
    case 8:
        lcd.write(5);
        lcd.write(3);
        break;
    case 9:
        lcd.write(5);
        lcd.write(4);
        break;
    case 10:
        lcd.write(5);
        lcd.write(5);
        break;
    case 11:
        lcd.write(5);
        lcd.write(5);
        lcd.write(1);
        break;
    case 12:
        lcd.write(5);
        lcd.write(5);
        lcd.write(2);
        break;
    case 13:
        lcd.write(5);
        lcd.write(5);
        lcd.write(3);
        break;
    case 14:
        lcd.write(5);
        lcd.write(5);
        lcd.write(4);
        break;
    case 15:
        lcd.write(5);
        lcd.write(5);
        lcd.write(5);
        break;
    case 16:
        lcd.write(5);
        lcd.write(5);
        lcd.write(5);
        lcd.write(1);
        break;
    case 17:
        lcd.write(5);
        lcd.write(5);
        lcd.write(5);
        lcd.write(2);
        break;
    case 18:
        lcd.write(5);
        lcd.write(5);
        lcd.write(5);
        lcd.write(3);
        break;
    case 19:
        lcd.write(5);
        lcd.write(5);
        lcd.write(5);
        lcd.write(4);
        break;
    case 20:
        lcd.write(5);
        lcd.write(5);
        lcd.write(5);
        lcd.write(5);
        break;
    case 21:
        lcd.write(5);
        lcd.write(5);
        lcd.write(5);
        lcd.write(5);
        lcd.write(1);
        break;
    case 22:
        lcd.write(5);
        lcd.write(5);
        lcd.write(5);
        lcd.write(5);
        lcd.write(2);
        break;
    case 23:
        lcd.write(5);
        lcd.write(5);
        lcd.write(5);
        lcd.write(5);
        lcd.write(3);
        break;
    case 24:
        lcd.write(5);
        lcd.write(5);
        lcd.write(5);
        lcd.write(5);
        lcd.write(4);
        break;
    case 25:
        lcd.write(5);
        lcd.write(5);
        lcd.write(5);
        lcd.write(5);
        lcd.write(5);
        break;
    case 26:
        lcd.write(5);
        lcd.write(5);
        lcd.write(5);
        lcd.write(5);
        lcd.write(5);
        lcd.write(1);
        break;
    case 27:
        lcd.write(5);
        lcd.write(5);
        lcd.write(5);
        lcd.write(5);
        lcd.write(5);
        lcd.write(2);
        break;
    case 28:
        lcd.write(5);
        lcd.write(5);
        lcd.write(5);
        lcd.write(5);
        lcd.write(5);
        lcd.write(3);
        break;
    case 29:
        lcd.write(5);
        lcd.write(5);
        lcd.write(5);
        lcd.write(5);
        lcd.write(5);
        lcd.write(4);
        break;
    case 30:
        lcd.write(5);
        lcd.write(5);
        lcd.write(5);
        lcd.write(5);
        lcd.write(5);
        lcd.write(5);
        break;
    case 31:
        lcd.write(5);
        lcd.write(5);
        lcd.write(5);
        lcd.write(5);
        lcd.write(5);
        lcd.write(5);
        lcd.write(1);
        break;
    case 32:
        lcd.write(5);
        lcd.write(5);
        lcd.write(5);
        lcd.write(5);
        lcd.write(5);
        lcd.write(5);
        lcd.write(2);
        break;
    case 33:
        lcd.write(5);
        lcd.write(5);
        lcd.write(5);
        lcd.write(5);
        lcd.write(5);
        lcd.write(5);
        lcd.write(3);
        break;
    case 34:
        lcd.write(5);
        lcd.write(5);
        lcd.write(5);
        lcd.write(5);
        lcd.write(5);
        lcd.write(5);
        lcd.write(4);
        break;
    case 35:
        lcd.write(5);
        lcd.write(5);
        lcd.write(5);
        lcd.write(5);
        lcd.write(5);
        lcd.write(5);
        lcd.write(5);
        break;
    case 36:
        lcd.write(5);
        lcd.write(5);
        lcd.write(5);
        lcd.write(5);
        lcd.write(5);
        lcd.write(5);
        lcd.write(5);
        lcd.write(1);
        break;
    case 37:
        lcd.write(5);
        lcd.write(5);
        lcd.write(5);
        lcd.write(5);
        lcd.write(5);
        lcd.write(5);
        lcd.write(5);
        lcd.write(2);
        break;
    case 38:
        lcd.write(5);
        lcd.write(5);
        lcd.write(5);
        lcd.write(5);
        lcd.write(5);
        lcd.write(5);
        lcd.write(5);
        lcd.write(3);
        break;
    case 39:
        lcd.write(5);
        lcd.write(5);
        lcd.write(5);
        lcd.write(5);
        lcd.write(5);
        lcd.write(5);
        lcd.write(5);
        lcd.write(4);
        break;
    case 40:
        lcd.write(5);
        lcd.write(5);
        lcd.write(5);
        lcd.write(5);
        lcd.write(5);
        lcd.write(5);
        lcd.write(5);
        lcd.write(5);
        break;
    }
}
