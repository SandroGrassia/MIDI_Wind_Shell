/*
   Midi Wind Shell
   Author: Sandro Grassia (info@lillasampler.it)
*/

#pragma once
#include <cstdint>
#include <string>

struct LiquidCrystal
{
    int bar_pixels = 0;
    std::string rows[2];
    int row = 0;
    int column = 0;
    LiquidCrystal(int, int, int, int, int, int, int)
    {
    }
    void begin(int, int)
    {
    }
    void createChar(int, uint8_t *)
    {
    }
    void clear()
    {
        rows[0] = rows[1] = "        ";
        setCursor(0, 0);
    }
    void setCursor(int x, int y)
    {
        column = x;
        row = y;
    }
    void print(char value)
    {
        if (column < 8)
        {
            rows[row][column++] = value;
        }
    }
    void print(const char *text)
    {
        while (*text)
        {
            print(*text++);
        }
    }
    void print(int value)
    {
        print(std::to_string(value).c_str());
    }
    void write(int value)
    {
        bar_pixels += value;
        print(static_cast<char>(value));
    }
};
