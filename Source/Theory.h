#pragma once
#include <juce_audio_utils/juce_audio_utils.h>

inline juce::String U (const char* s) { return juce::String::fromUTF8 (s); }

enum { GENRE, KEY, SCALE, MOOD, VOICING, BPM, HUMAN, SEED, BAR1, BAR2, BAR3, BAR4, NUM };
struct Note { double start, len; int pitch, vel; };
struct Song { std::vector<Note> notes; juce::StringArray names; };

inline Song makeSong (const std::array<int, NUM>& p)
{
    static const int scales[4][7] = { {0,2,4,5,7,9,11}, {0,2,3,5,7,8,10}, {0,2,3,5,7,8,11}, {0,2,3,5,7,9,10} };
    static const int moods[5][2][4] = {
        { {0,5,1,4}, {0,2,3,4} },   // romántico
        { {0,5,2,6}, {0,3,5,4} },   // triste
        { {0,3,4,3}, {0,4,3,4} },   // alegre
        { {0,5,4,4}, {0,1,0,4} },   // oscuro
        { {0,4,5,3}, {5,3,0,4} } }; // comercial
    static const int genreProg[7][4] = { {0,5,2,6}, {0,3,5,4}, {0,6,0,6}, {0,4,4,0}, {0,3,4,3}, {0,5,3,4}, {0,5,0,4} };
    // Un compás de 4/4 en semicorcheas: x = golpe
    static const char* rhythm[7] = { "x..x..x.x..x..x.", "x..x..x...x.x...", "..x...x...x...x.",
        "x.x.x.x.x.x.x.x.", "x..x..x...x.x.x.", "x......x..x.....", "x..............." };
    static const char* keys[12] = { "C","C#","D","D#","E","F","F#","G","G#","A","A#","B" };

    juce::Random rng (p[SEED] + 1);
    const int choice = rng.nextInt (3);
    const int* prog = choice == 2 ? genreProg[p[GENRE]] : moods[p[MOOD]][choice];
    const bool sevenths = p[VOICING] == 2 || p[MOOD] == 0;
    Song song;

    for (int bar = 0; bar < 4; ++bar)
    {
        auto tone = [&] (int i) { const int d = (p[BAR1 + bar] ? p[BAR1 + bar] - 1 : prog[bar]) + i; return p[KEY] + scales[p[SCALE]][d % 7] + 12 * (d / 7); };
        std::vector<int> chord { tone (0), tone (2), tone (4) };
        if (sevenths) chord.push_back (tone (6));
        if (p[VOICING] == 1) chord[1] += 12;
        if (p[VOICING] == 2) chord.push_back (tone (8));

        const int third = tone (2) - tone (0), fifth = tone (4) - tone (0), seventh = tone (6) - tone (0);
        juce::String name = keys[tone (0) % 12];
        if (third == 3) name << (fifth == 6 ? "dim" : "m");
        else if (fifth == 8) name << "aug";
        if (sevenths) name << (seventh == 11 ? "maj7" : "7");
        if (p[VOICING] == 2) name << "(9)";
        song.names.add (name);

        const juce::String pattern (rhythm[p[GENRE]]);
        for (int s = 0; s < 16; ++s)
        {
            if (pattern[s] != 'x') continue;
            int next = s + 1;
            while (next < 16 && pattern[next] != 'x') ++next;
            const double h = p[HUMAN] / 100.0;
            const double start = bar * 4 + s * 0.25 + rng.nextDouble() * 0.04 * h;
            const double end = bar * 4 + next * 0.25 - 0.05;
            for (int n : chord)
                song.notes.push_back ({ start, end - start, n + (p[MOOD] == 3 ? 36 : 48),
                                        92 + (int) ((rng.nextDouble() - 0.5) * 40 * h) });
        }
    }
    return song;
}
