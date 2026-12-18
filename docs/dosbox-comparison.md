# Checking the PC opening against DOSBox

The reference was the unmodified DOS executable and EPF from the PC disc.
A local DOSBox 0.74-3 build logged indexed VGA frames, palette updates,
mixer samples and OPL writes against emulated time. The port rendered
the same input at 320×200. No emulator or reference recordings ship with the game.

## Playback conditions

- DOSBox used the normal CPU core, 486 slow model, 40,000 fixed cycles, 16 MiB and SVGA S3.
- Sound Blaster 16 used address 220, IRQ 7, DMA 1 and high DMA 5. OPL ran
  at 49,716 Hz and the mixer at 44,100 Hz.
- Time zero was the first song setup, about 1.213 seconds after emulator startup.
  The English flag was confirmed 19.887 seconds later. No other input
  interrupted this opening. A second run left the flags unattended.
  A separate run advanced to the Village.

## What changed

The two logo screens now last 8.8 and 8.9 seconds. The selector advances
after about 27 seconds without input. The six translations have different
line counts. Each line moves ten pixels in 70 timer interrupts.
The English story takes 59.53 seconds including fades and the song change.

| Cue from first song setup | DOSBox | Port at 60 Hz |
| --- | ---: | ---: |
| Forest music starts | 80.843 s | 80.850 s |
| Title music starts | 128.190 s | 128.200 s |

The times above measure song selection before audio device latency.
Both transitions include about half a second of silence. The forest actors
use measured sprite positions and animation intervals. Between poses,
some movements can differ by a few pixels. The port keeps its own menu options.

## Sound

The game uses nine mono FM voices with the Sound Blaster configuration above.
Its timer divides 1,193,182 Hz by 19,800. Two 120 Hz HMI score ticks share
each interrupt, with a final odd tick occupying a full interrupt. This gives
first-theme, chase and Village loops of 46.812, 43.012 and 45.203 seconds.
The corresponding DOSBox key-on intervals were 46.813, 43.013 and 45.203 seconds.

For a repeatable comparison, align each score to the start of its register setup.
Downmix to mono at 44,100 Hz and split into consecutive 100 ms windows. Apply
a Hann window, take the FFT and combine each four adjacent bins by root sum
of squares. Average the cosine similarity of those spectra against DOSBox.
A score of 1 means matching spectral shape. This measure ignores overall gain
and does not establish that the recordings sound identical.

| Excerpt | Duration | dev.4 | dev.5 |
| --- | ---: | ---: | ---: |
| First theme | 46 s | 0.794 | 0.934 |
| Forest chase | 42 s | 0.755 | 0.956 |
| Title | 50 s | 0.741 | 0.971 |
| Village | 45 s | 0.757 | 0.961 |

These four comparisons cover DOS HMI playback. Other sound cards, Windows MIDI
and the cartridge have different playback paths. All 24 HMI tracks were rendered
through a loop to check levels. Voice stealing, instrument response and envelopes
remain approximations.
