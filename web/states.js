//
// Event / state management for the web interface.
//

import { applyConfig } from "./constants.js";
import {
  getData,
  hepEVD_GLOBAL_STATE,
  isRunningOnGitHubPages,
} from "./data_loader.js";
import { populateImages } from "./ui.js";

/**
 * Updates the UI for the state swapper based on the current state.
 *
 * @param {Function} renderStates - Map of render states.
 * @returns {Promise<void>} - A Promise that resolves when the UI has been updated.
 */
export async function updateStateUI(renderStates) {
  const stateDiv = document.getElementById("state_swapper");

  const stateIdPairs = await getAllStateInfo();

  // Only show the state swapper if there are multiple states.
  if (stateIdPairs === null || stateIdPairs.length === 1) {
    stateDiv.style.display = "none";
    return;
  } else {
    stateDiv.style.display = "";
  }

  // Since there are multiple states, populate the state swapper.
  const stateList = document.getElementById("state_dropdown");

  // Clear out the old states.
  while (stateList.firstChild) {
    stateList.removeChild(stateList.firstChild);
  }

  // Add the new states.
  stateIdPairs.forEach((idStatePair, index) => {
    const state = idStatePair.state;
    const listElement = document.createElement("li");
    listElement.classList.add("w-full");
    const newButton = document.createElement("li");
    newButton.style.textTransform = "capitalize";
    newButton.innerText = state.name;
    newButton.id = `state_${state.name}_${idStatePair.id}`;
    newButton.addEventListener("click", () =>
      setState(idStatePair.id, renderStates),
    );
    listElement.appendChild(newButton);
    stateList.appendChild(listElement);
  });

  const currentState = await getCurrentStateInfo();
  const currentStateButton = document.getElementById(`state_dropdown_button`);
  currentStateButton.innerText = currentState.name;

  // Update the next/previous buttons, if we are at the start or end of the list.
  const previousButton = document.getElementById("previous_state");
  const nextButton = document.getElementById("next_state");

  previousButton.disabled = currentState.name === stateIdPairs[0].state.name;
  nextButton.disabled =
    currentState.name === stateIdPairs.slice(-1)[0].state.name;
}

export async function reloadDataForCurrentState(renderStates) {
  const data = await getData();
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
  } = data;

  renderStates.forEach((state) => {
    state.updateData(
      particles,
      hits.filter((hit) => hit.position.dim === state.hitDim),
      mcHits.filter((hit) => hit.position.dim === state.hitDim),
      markers.filter((marker) => marker.position.dim === state.hitDim),
      detectorGeometry,
      stateInfo,
      light,
      graphs,
    );
  });

  // Update the images UI, hiding it if needed.
  populateImages(images);
  applyConfig(config, renderStates);

  // Stay on the current view, unless it is empty or turned off.
  const currentView = renderStates.get("3D").visible ? "3D" : "2D";
  const drawTarget = pickDrawTarget(renderStates, currentView);

  renderStates.forEach((state) => {
    state.setupUI(drawTarget, true);
    state.triggerEvent("fullUpdate");
  });
}

/**
 * Pick which view to draw: the preferred one, unless it is turned off or has
 * nothing to draw while the other view does.
 *
 * @param {Map} renderStates - Map of render states.
 * @param {string} preferred - The preferred view, "2D" or "3D".
 * @returns {string} The view to draw.
 */
export function pickDrawTarget(renderStates, preferred) {
  const other = preferred === "3D" ? "2D" : "3D";
  const preferredState = renderStates.get(preferred);
  const otherState = renderStates.get(other);

  if (!otherState.enabled) return preferred;
  if (!preferredState.enabled) return other;
  if (preferredState.hitSize === 0 && otherState.hitSize > 0) return other;

  return preferred;
}

/**
 * Retrieves the current state information from the server.
 *
 * @returns {Promise} A Promise that resolves with the JSON state information.
 */
export function getCurrentStateInfo() {
  if (hepEVD_GLOBAL_STATE.initialised) {
    return Promise.resolve(
      hepEVD_GLOBAL_STATE.state.states[hepEVD_GLOBAL_STATE.state.currentState],
    );
  }

  if (isRunningOnGitHubPages()) {
    return Promise.resolve(null);
  }

  return fetch("/stateInfo").then((response) => response.json());
}

/**
 * Fetches all state information.
 *
 * @returns {Promise} A Promise that resolves to a map of state IDs to state.
 */
export function getAllStateInfo() {
  if (hepEVD_GLOBAL_STATE.initialised) {
    const stateIdPairs = [];
    hepEVD_GLOBAL_STATE.state.states.forEach((state, index) => {
      stateIdPairs.push({ id: index, state });
    });

    return Promise.resolve(stateIdPairs);
  }

  if (isRunningOnGitHubPages()) {
    return Promise.resolve(null);
  }

  return fetch("/allStateInfo").then((response) => response.json());
}

/**
 * Sets the state of the application to the given state ID.
 *
 * @param {number} stateId - The ID of the state to set.
 * @param {Function} renderStates - Map of render states.
 */
export async function setState(stateId, renderStates) {
  if (hepEVD_GLOBAL_STATE.initialised) {
    hepEVD_GLOBAL_STATE.state.currentState = stateId;
  } else {
    await fetch(`/swap/id/${stateId}`);
  }

  await Promise.all([
    updateStateUI(renderStates),
    reloadDataForCurrentState(renderStates),
  ]);
}

/**
 * Fetches the next state and updates the UI accordingly.
 *
 * @param {Function} renderStates - Map of render states.
 *
 * @returns {void}
 */
export async function nextState(renderStates) {
  if (hepEVD_GLOBAL_STATE.initialised) {
    hepEVD_GLOBAL_STATE.nextState();
  } else {
    await fetch("/nextState");
  }

  await Promise.all([
    updateStateUI(renderStates),
    reloadDataForCurrentState(renderStates),
  ]);
}

/**
 * Fetches the previous state and updates the UI accordingly.
 *
 * @param {Function} renderStates - Map of render states.
 *
 * @returns {void}
 */
export async function previousState(renderStates) {
  if (hepEVD_GLOBAL_STATE.initialised) {
    hepEVD_GLOBAL_STATE.prevState();
  } else {
    await fetch("/previousState");
  }
  await Promise.all([
    updateStateUI(renderStates),
    reloadDataForCurrentState(renderStates),
  ]);
}
