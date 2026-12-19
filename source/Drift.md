# Drift · phase disperser

Drift is a stereo chain of second-order all-pass filters. It moves phase and leaves the level of each frequency unchanged. Amount selects 0 to 32 stages; at 0, audio passes through unchanged. Frequency sets the centre of the phase shift. Pinch narrows it.

Frequency and Pinch move smoothly over one host block. A new Amount fades in over 64 samples at most. Measurements against Disperser: [Drift-QA.md](Drift-QA.md).
