# ROCprof Compute Viewer Release Notes

## Highlights

- **SPM support for Navi4 (gfx12).** Open Streaming Performance Monitor (SPM) counter captures on their own or align them with a matching SQTT trace using SPM sample events. Derived counters can select individual shader arrays with `axis=SA`.
- **SQTT Markers (available in ROCm 10.2).** Use the Global View to see instrumented regions on the wave timeline and the marker flamegraph to compare time spent in each region. The viewer now uses code object IDs to resolve markers in JSON traces, and flamegraph tooltips show the marker name and source location when available.
- **Global View event track.** Inspect decoder events and kernel dispatches above the waves, grouped by shader engine. Overlapping events appear in separate lanes, and dispatches with a matching end event show their full duration. You can filter event types and collapse individual shader engines.
- **Instructions view.** ISA listings now color instruction mnemonics by type, fold sections by label, and offer optional line numbers. Resizable columns remember their widths across sessions.

## Fixes and improvements

- Fixed SPM loading for Navi4 captures with multiple dispatches and corrected sample alignment near capture boundaries when SPM and SQTT clocks differ.
- Corrected `SCLOCK` in derived SPM counters. It now measures the length of each sample window, so expressions such as `SQ_INSTS_VALU / SCLOCK` give a per-cycle rate when aligned to the shader clock.
- Fixed loading and display of traces that contain decoder events or dispatches but no waves.
- ISA search now ignores case, wraps in both directions, and reveals matches inside folded sections. The standard Find, Find Next, and Find Previous shortcuts are available.
- The ISA and source views look for an installed fixed-pitch font when the preferred fonts are unavailable. Long source lines now scroll fully into view with line numbers enabled.
- Plot and Hotspot margins follow the display's logical DPI. Legends wrap to fit the available width and indicate how many entries are hidden. Summary chart labels stay within the chart.
