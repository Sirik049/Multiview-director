# Performance benchmarks

## December 3, 2026

Initial performance test of Multiview Director 0.15.0-beta.1.

### Test configuration

- OBS Studio 32.2.1
- Three physical USB cameras
- Five preview tiles
- Preview scale: 150%
- OBS running at 60 FPS
- Streaming and recording inactive

### Results

| Configuration | CPU | RAM | Render time | Missed frames |
|---|---:|---:|---:|---:|
| Dock closed | 3.8% | 397.8 MB | 0.6 ms | 0 / 20991 |
| Dock open | 5.6% | 374.8 MB | 1.5 ms | 0 / 9591 |
| Dock closed + Virtual Camera | 4.6% | 445.6 MB | 1.3 ms | 0 / 3480 |
| Dock open + Virtual Camera | 5.8% | 445.9 MB | 2.5 ms | 0 / 3239 |

All four tests reported 60 FPS and zero missed rendering frames.

Opening the Director dock increased observed CPU usage
by 1.2 to 1.8 percentage points.

### Limitations

These are preliminary measurements on a single computer.
CPU values are individual readings, not long-term averages.
The plugin remained installed during all tests.
GPU utilization was not separately measured.
Virtual Camera ran without reported rendering or encoding lag,
but external application output has not yet been verified.

Results may vary depending on hardware, sources and OBS settings.

---

SirikStudios
