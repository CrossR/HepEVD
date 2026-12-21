//
// Light Detector Controls
//
// A slim bar to move through the light detector responses in time: show the
// whole event (the default), step through time steps, or play them. It starts
// collapsed to a small chip in the bottom left corner (clear of the 2D scale bar, which is
// only in the 2D view), to stay out of the way of the event, and has a
// settings panel for the time step and colour scale.
//

import { lightColour } from "./light_state.js";
import {
  DEFAULT_BOX_OPACITY,
  LIGHT_SIZE_MAX,
  LIGHT_SIZE_MIN,
} from "./light.js";

const PLAYBACK_INTERVAL = 250; // ms between time steps.

let controls = undefined;
let renderState = undefined;
let timer = undefined;
let expanded = false;

// Display settings. These are kept as you move between events.
const display = {
  shown: true, // The light at all.
  outlines: true, // The outline of every detector.
  boxes: true, // The filled boxes of those with light.
  opacity: DEFAULT_BOX_OPACITY,
  minFraction: 0, // Hide detectors below this fraction of the colour scale.
  sizeLog: 0, // log10 of the box size multiplier.
};

/**
 * Make the controls, the first time they are needed.
 *
 * @returns {Object} The control elements.
 */
function getControls() {
  if (controls) return controls;

  const css = (colour) =>
    `rgb(${colour.map((c) => Math.round(c * 255)).join(",")})`;

  const root = document.createElement("div");
  root.id = "light_controls";
  root.className = "light_controls";
  root.style.display = "none";
  root.innerHTML = `
    <div id="light_settings" class="light_panel" style="display: none">
      <label class="light_setting"
        title="Each step shows the light seen in this much time">
        <span>Time per step</span>
        <span>
          <input id="light_step_width" type="number" min="0" step="any"
            class="input input-xs" />
          <span id="light_unit">us</span>
        </span>
      </label>
      <div id="light_step_count" class="light_note"></div>
      <label class="light_setting"
        title="Log makes dim detectors easier to see next to bright ones">
        <span>Colour scale</span>
        <select id="light_scale" class="select select-xs">
          <option value="log">Logarithmic</option>
          <option value="linear">Linear</option>
        </select>
      </label>
      <label class="light_setting" title="Show the grey outline of every detector, even dark ones">
        <span>Detector outlines</span>
        <input id="light_outlines" type="checkbox" class="checkbox checkbox-xs" checked />
      </label>
      <label class="light_setting" title="Show the filled boxes of the detectors that saw light">
        <span>Filled boxes</span>
        <input id="light_boxes" type="checkbox" class="checkbox checkbox-xs" checked />
      </label>
      <label class="light_setting" title="How see-through the filled boxes are">
        <span>Opacity</span>
        <input id="light_opacity" type="range" min="0.05" max="1" step="0.05"
          value="${DEFAULT_BOX_OPACITY}" class="range range-xs range-primary" />
      </label>
      <label class="light_setting" title="Hide detectors that saw less light than this, as a fraction of the colour scale">
        <span>Hide dimmer than</span>
        <span>
          <input id="light_cut" type="range" min="0" max="0.95" step="0.05" value="0"
            class="range range-xs range-primary" />
          <span id="light_cut_value">0%</span>
        </span>
      </label>
      <label class="light_setting"
        title="Draw the detector boxes bigger or smaller (they already have a minimum size so they can be seen)">
        <span>Box size</span>
        <span>
          <input id="light_size" type="range" min="${Math.log10(LIGHT_SIZE_MIN)}"
            max="${Math.log10(LIGHT_SIZE_MAX)}" step="0.05" value="0"
            class="range range-xs range-primary" />
          <span id="light_size_value">1x</span>
        </span>
      </label>
    </div>
    <div class="light_bar">
      <button id="light_toggle" class="btn btn-xs btn-primary"
        title="Show or hide the light detector controls">Light</button>
      <button id="light_visible" class="btn btn-xs btn-primary"
        title="Show or hide all the light detectors (L)">&#128065;</button>
      <button id="light_play" class="btn btn-xs btn-primary"
        title="Play through time">&#9654;</button>
      <span id="light_full" class="light_full">
        <button id="light_all" class="btn btn-xs btn-primary"
          title="Show all the light in the event, not one time step">All</button>
        <button id="light_previous" class="btn btn-xs btn-primary"
          title="Previous time step">&#9664;</button>
        <button id="light_next" class="btn btn-xs btn-primary"
          title="Next time step">&#9654;</button>
        <input id="light_slider" type="range" min="0" max="0" value="0"
          class="range range-xs range-primary light_slider"
          title="Drag to move through time (all the way left is the whole event)" />
        <span id="light_label" class="light_label"></span>
        <span class="light_legend" title="Light seen by each detector (PE)">
          <span id="light_legend_low">0</span>
          <span class="light_gradient"
            style="background: linear-gradient(to right, ${css(lightColour(0))}, ${css(lightColour(1))})"></span>
          <span id="light_legend_high"></span>
          PE
        </span>
        <button id="light_settings_button" class="btn btn-xs btn-primary"
          title="Time step and colour scale settings">&#9881;</button>
      </span>
    </div>`;
  document.body.appendChild(root);

  const get = (id) => root.querySelector(`#${id}`);
  controls = {
    root,
    settings: get("light_settings"),
    toggle: get("light_toggle"),
    full: get("light_full"),
    play: get("light_play"),
    all: get("light_all"),
    previous: get("light_previous"),
    next: get("light_next"),
    slider: get("light_slider"),
    label: get("light_label"),
    legendHigh: get("light_legend_high"),
    settingsButton: get("light_settings_button"),
    stepWidth: get("light_step_width"),
    stepCount: get("light_step_count"),
    unit: get("light_unit"),
    scale: get("light_scale"),
    size: get("light_size"),
    sizeValue: get("light_size_value"),
    visible: get("light_visible"),
    outlines: get("light_outlines"),
    boxes: get("light_boxes"),
    opacity: get("light_opacity"),
    cut: get("light_cut"),
    cutValue: get("light_cut_value"),
  };

  controls.toggle.addEventListener("click", () => {
    expanded = !expanded;
    updateVisibility();
  });
  controls.settingsButton.addEventListener("click", () => {
    const hidden = controls.settings.style.display === "none";
    controls.settings.style.display = hidden ? "flex" : "none";
  });

  controls.slider.addEventListener("input", () => {
    stop();
    move(() => renderState.lightData.setPosition(+controls.slider.value));
  });
  controls.previous.addEventListener("click", () => {
    stop();
    move(() => renderState.lightData.step(-1));
  });
  controls.next.addEventListener("click", () => {
    stop();
    move(() => renderState.lightData.step(1));
  });
  controls.all.addEventListener("click", () => {
    stop();
    move(() => renderState.lightData.setPosition(0));
  });
  controls.play.addEventListener("click", () => (timer ? stop() : play()));

  controls.stepWidth.addEventListener("change", () => {
    const light = renderState?.lightData;
    if (!light) return;

    stop();
    move(() => light.setBinWidth(+controls.stepWidth.value));
  });
  controls.scale.addEventListener("change", () => {
    move(() => (renderState.lightData.log = controls.scale.value === "log"));
  });

  controls.size.addEventListener("input", () => {
    display.sizeLog = +controls.size.value;
    apply((drawing) => drawing.setSizeScale(10 ** display.sizeLog));
  });
  controls.visible.addEventListener("click", () => toggleVisible());
  controls.outlines.addEventListener("change", () => {
    display.outlines = controls.outlines.checked;
    apply((drawing) => drawing.setOutlineVisible(display.outlines));
  });
  controls.boxes.addEventListener("change", () => {
    display.boxes = controls.boxes.checked;
    apply((drawing) => drawing.setBoxesVisible(display.boxes));
  });
  controls.opacity.addEventListener("input", () => {
    display.opacity = +controls.opacity.value;
    apply((drawing) => drawing.setBoxOpacity(display.opacity));
  });
  controls.cut.addEventListener("input", () => {
    display.minFraction = +controls.cut.value;
    apply((drawing) => drawing.setMinFraction(display.minFraction));
  });

  // L shows or hides the light, unless typing in a field.
  document.addEventListener("keydown", (event) => {
    if (event.key !== "l" && event.key !== "L") return;
    if (event.ctrlKey || event.metaKey || event.altKey) return;
    if (["INPUT", "SELECT", "TEXTAREA"].includes(event.target?.tagName)) return;
    if (controls.root.style.display === "none") return;
    toggleVisible();
  });

  return controls;
}

/**
 * Apply a change to the current light drawing, update the labels to match,
 * and redraw.
 *
 * @param {Function} change - Called with the LightDrawing.
 */
function apply(change) {
  syncDisplay();
  const drawing = renderState?.lightDrawing;
  if (!drawing) return;

  change(drawing);
  renderState.triggerEvent("change");
}

/**
 * Show or hide all of the light.
 */
function toggleVisible() {
  display.shown = !display.shown;
  syncDisplay();
  if (renderState?.lightGroup) renderState.lightGroup.visible = display.shown;
  renderState?.triggerEvent("change");
}

/**
 * Make the controls show the display settings.
 */
function syncDisplay() {
  if (!controls) return;

  controls.visible.style.opacity = display.shown ? "1" : "0.45";
  controls.visible.title = display.shown
    ? "Hide all the light detectors (L)"
    : "Show the light detectors (L)";
  controls.outlines.checked = display.outlines;
  controls.boxes.checked = display.boxes;
  controls.opacity.value = display.opacity;
  controls.cut.value = display.minFraction;
  controls.cutValue.textContent = `${Math.round(display.minFraction * 100)}%`;
  controls.size.value = display.sizeLog;
  const scale = 10 ** display.sizeLog;
  controls.sizeValue.textContent = `${scale.toFixed(scale < 1 ? 2 : 1)}x`;
}

/**
 * Put the display settings onto a freshly drawn light state.
 *
 * @param {RenderState} state - The render state with the drawing.
 */
function applyDisplay(state) {
  const drawing = state.lightDrawing;
  if (state.lightGroup) state.lightGroup.visible = display.shown;
  if (!drawing) return;

  drawing.setOutlineVisible(display.outlines);
  drawing.setBoxesVisible(display.boxes);
  drawing.setBoxOpacity(display.opacity);
  drawing.minFraction = display.minFraction;
  drawing.setSizeScale(10 ** display.sizeLog);
}

/**
 * Change the light state, then redraw it and update the controls.
 *
 * @param {Function} change - Makes the change to the light state.
 */
function move(change) {
  if (!renderState?.lightData) return;

  change();
  renderState.lightDrawing?.update();
  renderState.triggerEvent("change");
  updateLabel();
}

function play() {
  const light = renderState?.lightData;
  if (!light || !light.hasTime) return;

  controls.play.innerHTML = "&#10074;&#10074;";
  controls.play.title = "Pause";
  timer = setInterval(() => move(() => light.step(1, true)), PLAYBACK_INTERVAL);
}

function stop() {
  if (timer) clearInterval(timer);
  timer = undefined;

  if (controls) {
    controls.play.innerHTML = "&#9654;";
    controls.play.title = "Play through time";
  }
}

/**
 * Format a number with only as many decimals as are useful.
 *
 * @param {number} value - The number to format.
 * @param {number} resolution - The smallest difference that matters.
 * @returns {string} The formatted number.
 */
function format(value, resolution) {
  const decimals = resolution >= 10 ? 0 : resolution >= 1 ? 1 : 3;
  return value.toFixed(decimals);
}

/**
 * Update the label, slider and settings to match the light state.
 */
function updateLabel() {
  const light = renderState?.lightData;
  if (!controls || !light) return;

  const total = light.totalPE;
  const pe = total >= 100 ? total.toFixed(0) : total.toFixed(1);
  const range = light.timeRange;

  controls.label.textContent = range
    ? `${format(range[0], light.binWidth)} to ${format(range[1], light.binWidth)} ${light.timeUnit}  |  ${pe} PE`
    : `Whole event  |  ${pe} PE`;

  controls.unit.textContent = light.timeUnit;
  controls.slider.max = light.nBins;
  controls.slider.value = light.position;

  const scale = light.scale;
  controls.legendHigh.textContent =
    scale >= 100 ? scale.toFixed(0) : scale.toFixed(1);

  if (document.activeElement !== controls.stepWidth)
    controls.stepWidth.value = light.hasTime ? light.binWidth : "";
  controls.stepCount.textContent = light.hasTime
    ? `${light.nBins} steps across ${format(light.maxTime - light.minTime, light.binWidth)} ${light.timeUnit}`
    : "No timed responses";
  controls.scale.value = light.log ? "log" : "linear";
}

/**
 * Show the whole bar, or just the chip, and the settings if asked for.
 */
function updateVisibility() {
  if (!controls) return;

  controls.full.style.display = expanded ? "inline-flex" : "none";
  controls.toggle.textContent = expanded ? "Light \u25BE" : "Light \u25B8";
  if (!expanded) controls.settings.style.display = "none";
}

/**
 * Hook the controls up to a render state's light data (or take them away if it
 * has none). Only the 3D view has light detectors.
 *
 * @param {RenderState} state - The render state to control.
 */
export function bindLightControls(state) {
  stop();
  renderState = state;

  const light = state.lightData;
  const elements = getControls();

  const timed = light?.hasTime ?? false;
  [
    elements.slider,
    elements.previous,
    elements.play,
    elements.next,
    elements.all,
    elements.stepWidth,
  ].forEach((element) => (element.disabled = !timed));

  updateVisibility();
  applyDisplay(state);
  syncDisplay();
  if (light) updateLabel();

  showLightControls(state);
}

/**
 * Show the controls if the 3D view has light and is the one being shown.
 *
 * @param {RenderState} state - The 3D render state.
 */
export function showLightControls(state) {
  if (!controls || state !== renderState) return;

  const show = state.visible && !!state.lightData;
  controls.root.style.display = show ? "block" : "none";

  if (!show) stop();
}
