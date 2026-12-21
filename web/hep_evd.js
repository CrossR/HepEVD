//
// HepEVD
//

import * as THREE from "three";
import Stats from "three/addons/libs/stats.module.js";

import { setProjection } from "./camera_and_controls.js";
import { THEME, applyConfig } from "./constants.js";
import { getData } from "./data_loader.js";
import { setupMouseOverInteractions } from "./interactions.js";
import { RenderState } from "./render_state.js";
import { animate, onWindowResize } from "./rendering.js";
import {
  nextState,
  pickDrawTarget,
  previousState,
  updateStateUI,
} from "./states.js";
import {
  fixThemeButton,
  loadState,
  pickColourscheme,
  populateImages,
  quitEvd,
  saveState,
  screenshotEvd,
  setupMobileUI,
  toggleTheme,
} from "./ui.js";

// Set off the data loading straight away.
// For big events, this can take a while, so we want to do it in parallel with
// the rest of the setup.
const data = getData();

// Do some initial threejs setup...
const threeDCamera = new THREE.PerspectiveCamera(
  50,
  window.innerWidth / window.innerHeight,
  0.1,
  1e6,
);
const twoDCamera = new THREE.OrthographicCamera(
  window.innerWidth / -2,
  window.innerWidth / 2,
  window.innerHeight / 2,
  window.innerHeight / -2,
  -1,
  1e6,
);
const renderer = new THREE.WebGLRenderer({
  alpha: true,
  antialias: true,
  powerPreference: "high-performance",
});
renderer.shadowMap.autoUpdate = false;
renderer.shadowMap.enabled = false;

// Add FPS counter for debugging.
const stats = new Stats();
stats.domElement.style.cssText = "position:absolute; bottom:0px; right:0px;";
renderer.setSize(window.innerWidth, window.innerHeight);

const themeName = localStorage.getItem("themeInfo") ?? "dark";
renderer.setClearColor(THEME[themeName]);

document.body.appendChild(renderer.domElement);
document.body.appendChild(stats.dom);

// Prevent the browser default action for click-and-drag events, on
// the renderer's canvas element, so that we can handle them ourselves.
//
// Without this, we get the browser trying to drag the canvas around,
// which gives that annoying 'ghosting' effect when you try to
// drag the mouse around to rotate the camera.
renderer.domElement.addEventListener("dragstart", function (event) {
  event.preventDefault();
});

// Now we need to wait for the data to load...
const {
  hits,
  mcHits,
  markers,
  particles,
  images,
  light,
  graphs,
  detectorGeometry,
  stateInfo,
  config,
} = await data;

// And use that data to setup the initial rendering states.
const threeDRenderer = new RenderState(
  "3D",
  threeDCamera,
  renderer,
  particles,
  hits.filter((hit) => hit.position.dim === "3D"),
  mcHits.filter((hit) => hit.position.dim === "3D"),
  markers.filter((marker) => marker.position.dim === "3D"),
  detectorGeometry,
  stateInfo,
  light,
  graphs,
);
const twoDRenderer = new RenderState(
  "2D",
  twoDCamera,
  renderer,
  particles,
  hits.filter((hit) => hit.position.dim === "2D"),
  mcHits.filter((hit) => hit.position.dim === "2D"),
  markers.filter((marker) => marker.position.dim === "2D"),
  detectorGeometry,
  stateInfo,
  null,
  graphs,
);
threeDRenderer.otherRenderer = twoDRenderer;
twoDRenderer.otherRenderer = threeDRenderer;
const renderStates = new Map([
  ["3D", threeDRenderer],
  ["2D", twoDRenderer],
]);

// Process any GUI config overrides...
applyConfig(config, renderStates);

// Prefer drawing 3D hits, but draw 2D if it has more, or 3D is turned off.
const defaultDraw = pickDrawTarget(
  renderStates,
  threeDRenderer.hitSize < twoDRenderer.hitSize ? "2D" : "3D",
);

// For each of the 2D + 3D renderers, setup and render the geometry and hits,
// but only show the default one, as picked above.
renderStates.forEach((state) => {
  state.setupUI(defaultDraw).catch((error) => console.error("HepEVD:", error));
});

// Finally, animate the scene.
animate(renderer, renderStates, stats);

// Now that we've animated once, hook up event listeners for any change.
renderStates.forEach((state) => {
  state.addEventListener("fullUpdate", () => {
    state.renderEvent(true);
    animate(renderer, renderStates, stats);
  });
  state.addEventListener("change", () => {
    animate(renderer, renderStates, stats);
  });
  state.controls.addEventListener("change", () => {
    animate(renderer, renderStates, stats);
  });
});

// Final tidy ups.
// Hook up various global events and tidy functions.
setupMobileUI(renderer);
populateImages(images);
document.screenshotEvd = () => screenshotEvd(renderer, renderStates);
document.quitEvd = () => quitEvd(renderStates);
document.toggleTheme = () => toggleTheme(renderStates);
document.saveState = () => saveState(renderStates);
document.loadState = () => loadState(renderStates);
document.pickColourscheme = () => pickColourscheme(renderStates);
document.nextState = () => nextState(renderStates);
document.prevState = () => previousState(renderStates);
window.addEventListener(
  "resize",
  () => {
    onWindowResize(threeDRenderer, renderer);
    onWindowResize(twoDRenderer, renderer);
  },
  false,
);
document.resetView = () => {
  threeDRenderer.resetView();
  twoDRenderer.resetView();
};
document.setProjection = (plane) => {
  const state3D = renderStates.get("3D");
  if (state3D) setProjection(state3D, plane);
};
fixThemeButton();
updateStateUI(renderStates).catch((error) => console.error("HepEVD:", error));

// Add in interactions...
if (!config.disableMouseOver) {
  setupMouseOverInteractions(renderer.domElement, renderStates);
}
