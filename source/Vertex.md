# Vertex · 32-band parametric equalizer

Click the 0 dB line to add a filter, then drag it. Choose a Shape: Peak, Low shelf, High shelf, Notch, Low cut or High cut. Peak and the shelves use Gain; the cuts and Notch ignore it. Higher Q narrows a peak or notch, and raises the resonance of a cut or shelf. Slope runs from 6 to 96 dB/oct. Offset moves all filters by the same number of semitones.

EQ Mode selects Left/Right or Mid/Side. Each filter works on both channels (Stereo), on A (left or mid) or on B (right or side). While Link is on, new filters are added in stereo. Mix scales every gain and does not affect cuts and notches.

Oversample Auto uses 2x below 72 kHz and adds 15 samples of latency. Off has none.

Shape and Link are saved with the plugin but are not host parameters, as on the reference (Slice EQ). Measurements and known gaps: [Vertex-QA.md](Vertex-QA.md).
