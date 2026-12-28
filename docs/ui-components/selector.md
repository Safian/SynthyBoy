# SELECTOR: route cell (catalogue)

The Osc header route cell lives in the Selector component (`components/native/selector/selector.py`, test: `scripts/tests/test_native_selector_filter.py`, pictures: `components/native/selector/img/`).

## Variants and tokens

- **Header route cell (`filter.route` in `components/sizes.json`)**: `width` 150, `height` 40 (`height.intermediate`), `pad_x` 4, `font` 22 em (host height 33.5), used by the Osc header (`filterSelectorRoute_150x40` / `NativeInactive filterSelectorRoute_150x40` / `NativeActive filterSelectorRoute_150x40` in `skin/defs_osc.json`). Built by `selector.list_cell_definition` with the `route` variant. It uses the dropdown face (`filter_selector_route_150x40.png`, dimmed `filter_selector_route_150x40_off.png`), a centred `Value` Label bound to `Data` (`"Filter 1"`, `"Filter 1+2"`, `"Effects"`, `"Direct Out"`, `4 0 142 40`), a `Focus` ring, and a proportional `list open` Button (`ListOpen`, `acceptsHWFocus: "Yes"`).

## States

- **Route cell (`150 x 40`)**: active (`filterSelectorRoute_150x40`) shows the route name in `text.value` and opens the route list on tap (`ListOpen`); inactive (`NativeInactive filterSelectorRoute_150x40`) shows the dimmed face and `inactive.preview.light` text with mouse presses disabled.
