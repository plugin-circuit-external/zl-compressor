# ZL Compressor

A WCLAP port of [ZL Compressor](https://github.com/ZL-Audio/ZLCompressor) by zsliu98 (AGPL-3.0, release 0.6.1). It is not an
official build.

Build: `scripts/build-port.sh ../zl-compressor` in `circuit-forge`. It needs the submodules `highway` and `zldsp_fft`, not `JUCE`.

## What works

Tried by script in the kit's test page, in Chromium, WebKit and Firefox:

- all controls of the compressor, the panels at the left, the curves, the histogram and the meters
- the equalizer in the sidechain with its analyser, solo, listening to the sidechain, the external sidechain
- learning the makeup gain
- presets: saving, groups, importing, loading, also after reopening
- the settings with colours, and the size, also after reopening
- loading a state with the editor open, and editing, loading a state and reopening while the host runs no audio

The sound of the unchanged original with its own JUCE and of these sources with the kit's JUCE is identical to the bit in 570
renders of 1.6 s: all styles, directions and oversampling rates, sidechain connected, silent and missing, mono and stereo.

`module.wasm` differs from the original on ARM, because WebAssembly has no fused multiply-add. In 9 settings rendered for 30 s the
difference was at most 0.0003 in 8 of them, but 0.07 in the ninth (Inflate with the clipper's drive at 99). There the original built
without fused multiply-add differs from the original by just as much, and the module equals it to the bit. Against that build, the
module's difference was at most 0.0003 in all 9.

## What doesn't

- The original keeps settings and presets in files for all its instances. Here they are kept as long as the plugin is loaded, and
  beyond that only if the host gives the plugin a folder. A setting changed less than a second before the editor closes may be lost.
- The folder button of the presets imports files, as there is no folder to show. The folder button of the settings does nothing.
- Names of presets show gaps for characters outside of the fonts: these have Latin letters, but of Chinese and Japanese only the
  characters in the tooltips. The names themselves are kept.
- While the host runs no audio, a new latency (oversampling, lookahead) is reported with the next block, as in the original.
- As in the original, listening to the sidechain is silent with a mono input and a stereo sidechain.

Not tested: the page in a native host, long sessions, touch.

## What was changed

- `PluginProcessor.cpp`: no editor with `ZLCOMPRESSOR_HEADLESS`. `module.wasm` plays and has no editor, `ui.wasm` holds a second
  processor that is only edited and shown.
- `compress_controller`, `equalize_controller.hpp`, `lufs_matcher.hpp`: the latency is reported in `prepare()` as well, before only
  after the first block. Access to values that the editor shows and sets, to pass them between the two processors.
- `worker_thread.hpp`, `curve_panel`, `response_panel`: the threads that calculate the curves run from the message loop with
  `ZLCOMPRESSOR_NO_THREADS`.
- `logo_panel.cpp`: the name in place of the logos with `ZLCOMPRESSOR_TEXT_LOGO`.
- `preset_browser`: importing files with `ZLCOMPRESSOR_IMPORT_PRESETS`. Presets and groups whose name starts with `~` were written
  outside of the presets' folder.
- `compact_combobox`, `item_tooltip.hpp`: tooltips of menu items without the author's changes to JUCE.

## Licences

- The logos of ZL Audio and of ZL Compressor aren't covered by the AGPL, says the README. They are left out.
- Inter is under the OFL. Its subset is ASCII only: the translated tooltips use a subset of Noto Sans SC (OFL).
- The README credits Material Symbols (Apache-2.0) without saying for which icons.
