# Contour · 31-band graphic equalizer

Use **Linked** to apply bank A to both channels. In **Left / Right**, bank A controls the left channel and B controls the right. In **Mid / Side**, A changes the shared signal and B changes the stereo difference. Start with Depth at 100%. At zero, the curve becomes flat. Negative Depth reverses boosts and cuts. Master Output applies after the dry/wet blend.

The [Carve EQ manual](https://kilohearts.com/docs/carve_eq) describes 31 third-octave bands and two stereo domains. Contour uses 31 fixed centers from 20 Hz through 20 kHz per bank. It uses interacting peak filters, with adjacent-band correction. A requested gain is a target. It can differ from the measured response at that center.

## Verification

The Windows VST3 tests used 512-sample blocks, 48,000 samples and a quarter-scale impulse. Responses below were measured at 48 kHz unless otherwise indicated.

- At 44.1, 48 and 96 kHz, Contour returned the neutral impulse exactly. The largest absolute sample error from the installed Carve EQ at neutral was below 0.000000000001.
- Both devices delivered +9.00 dB at 1 kHz with +9 dB master gain.
- A +6 dB adjustment at 1 kHz registered +5.995 dB in both linked channels. In Left / Right mode, A affected only the left channel and B only the right. In Mid / Side mode, A affected identical-channel impulses and B affected opposite-polarity impulses. The untouched component stayed within 0.001 dB of unity.
- A Depth setting of −100% changed the measured boost to −5.989 dB. At 0% the signal was unchanged.

Separate +6 dB tests measured +6.22 dB at 20 Hz, +6.002 dB at 8 kHz, +6.004 dB at 16 kHz and +5.997 dB at 20 kHz. The lowest center has only one adjacent band, so expect a larger discrepancy at that edge.

The installed Carve EQ exposed five parameters to this test host, including global gain, mix and stereo mode. The individual bands were unavailable through that interface. These measurements validate Contour's routing and response but cannot establish a band-by-band match to Carve EQ. Contour has its own automation IDs and state format.

