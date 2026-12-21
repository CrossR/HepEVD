//
// Data Loader
//

import { decodeState } from "./state_format.js";
import { addCitation } from "./ui.js";

// This is a global variable that will be used to store the state of the event
// display, when running on GitHub Pages.
//
// Is it ideal to have a global variable like this? Obviously not, but the
// alternative would make the code for loading data from a GitHub Gist URL
// much more spread out, and ingrained across multiple files. The event
// display is a development tool first and foremost, whereas the loading
// of data from a GitHub Gist URL is only really useful for the purposes of
// outreach or as a demo.
//
// When running on a server, this variable will be undefined.
// When running on GitHub Pages, this variable will be set to an object with
// the following structure:
//    - numberOfStates: The number of states in the event display.
//    - currentState: The current state of the event display.
//    - states: An array of objects, each of which contains the following:
//      - url: The URL for the state.
//      - description: A description of the state.
//    - detectorGeometry: The detector geometry for the event display.
//    - rootUrl: The root URL for the event display, which can be used to construct URLs for each state.
// If the input github gist URL is a single JSON object, then this variable
// will be undefined.
export var hepEVD_GLOBAL_STATE = {
  _state: null,

  get initialised() {
    return this._state !== null;
  },

  get state() {
    return this._state;
  },

  set state(state) {
    this._state = state;
  },

  nextState() {
    if (!this.initialised) return;

    this.state.currentState =
      (this.state.currentState + 1) % this.state.states.length;
  },

  prevState() {
    if (!this.initialised) return;

    this.state.currentState =
      (this.state.currentState - 1 + this.state.states.length) %
      this.state.states.length;
  },
};

// Are we running on GitHub Pages?
export function isRunningOnGitHubPages() {
  return window.location.hostname.includes("github.io");
}

async function getDataWithProgress(url) {
  const response = await fetch(url);

  if (!response.ok) {
    const message = await response.text();
    throw new Error(
      `HepEVD: Failed to load ${url} (${response.status}): ${message}`,
    );
  }

  const reader = response.body.getReader();
  const contentLength = +response.headers.get("Content-Length");
  const loadingBar = document.getElementById("loading_bar_data");

  if (contentLength && contentLength > 250) {
    loadingBar.style.display = "block";
  } else {
    loadingBar.style.display = "none";
  }

  let receivedLength = 0;
  let chunks = [];

  while (true) {
    const { done, value } = await reader.read();

    if (done) {
      break;
    }

    chunks.push(value);
    receivedLength += value.length;

    const percent = Math.round((receivedLength / contentLength) * 100);

    if (contentLength && contentLength > 250)
      loadingBar.style.width = percent + "%";
  }

  let chunksAll = new Uint8Array(receivedLength);
  let position = 0;
  for (let chunk of chunks) {
    chunksAll.set(chunk, position);
    position += chunk.length;
  }

  // Published state files may be compressed (see tools/publish_gist.py).
  if (url.endsWith(COMPRESSED_SUFFIX))
    chunksAll = await decompressFile(chunksAll);

  let result = new TextDecoder("utf-8").decode(chunksAll);

  if (contentLength && contentLength > 250) loadingBar.style.display = "none";

  return JSON.parse(result);
}

// Compressed files are gzipped, then base64 encoded, as Gists only take text.
const COMPRESSED_SUFFIX = ".gz.b64";

/**
 * Decompress a gzipped, then base64 encoded, file.
 *
 * @param {Uint8Array} bytes - The file contents.
 * @returns {Promise<Uint8Array>} The decompressed contents.
 */
async function decompressFile(bytes) {
  const base64 = new TextDecoder().decode(bytes).trim();

  // Use the fast built-in decoder where the browser has one.
  const gzipped = Uint8Array.fromBase64
    ? Uint8Array.fromBase64(base64)
    : Uint8Array.from(atob(base64), (c) => c.charCodeAt(0));

  const stream = new Blob([gzipped])
    .stream()
    .pipeThrough(new DecompressionStream("gzip"));
  return new Uint8Array(await new Response(stream).arrayBuffer());
}

/**
 * Turn a state (from /state, or a saved state file) into the data the web UI
 * uses, alongside the detector geometry and config.
 *
 * @param {Object} rawState - The state, as sent by the server.
 * @param {Object} detectorGeometry - The detector geometry.
 * @param {Object} config - The GUI config.
 * @param {Object} stateInfo - The state info, if known (else built from the state).
 * @returns {Object} The data for the web UI.
 */
function toEventData(rawState, detectorGeometry, config, stateInfo) {
  const state = decodeState(rawState);

  return {
    hits: state.hits,
    mcHits: state.mcHits,
    markers: state.markers,
    particles: state.particles,
    images: state.images,
    light: state.light,
    graphs: state.graphs,
    detectorGeometry: detectorGeometry,
    stateInfo: stateInfo ?? { name: state.name, mcTruth: state.mcTruth },
    config: config ?? {},
  };
}

// Simple function to pull down all data from the server.
async function loadServerData() {
  const [state, detectorGeometry, stateInfo, config] = await Promise.all([
    getDataWithProgress("state"),
    getDataWithProgress("geometry"),
    getDataWithProgress("stateInfo"),
    getDataWithProgress("config"),
  ]);

  return toEventData(state, detectorGeometry, config, stateInfo);
}

/**
 * Get the URL for a state file. Each state can give its own full URL, but
 * otherwise its file name is relative to the root URL.
 *
 * @param {Object} state - The state entry, from the info file.
 * @param {string} rootUrl - The root URL for the state files.
 * @returns {string} The URL for the state file.
 */
function getStateUrl(state, rootUrl) {
  return state.url ? state.url : rootUrl + state.file_name;
}

/**
 * Updates the external data by fetching new data from the specified URL.
 *
 * @returns {Promise<Object>} An object containing the updated data, including hits, mcHits, markers, particles, and detectorGeometry.
 */
async function updateExternalData() {
  const newData =
    hepEVD_GLOBAL_STATE.state.states[hepEVD_GLOBAL_STATE.state.currentState];
  const newDataUrl = getStateUrl(newData, hepEVD_GLOBAL_STATE.state.rootUrl);
  const newStateData = await getDataWithProgress(newDataUrl);

  return toEventData(
    newStateData,
    hepEVD_GLOBAL_STATE.state.detectorGeometry,
    hepEVD_GLOBAL_STATE.state.config,
  );
}

// Load data from an external URL, i.e. a GitHub Gist.
async function loadExternalData(url) {
  // Data can come from anywhere served over HTTPS (a Gist, a repo, etc.), or
  // from this site itself.
  const dataUrl = new URL(url, window.location.href);

  if (
    dataUrl.protocol !== "https:" &&
    dataUrl.origin !== window.location.origin
  ) {
    throw new Error(`HepEVD: Data must be loaded over HTTPS, not ${url}`);
  }

  // Check if we've already loaded the data for this state.
  if (hepEVD_GLOBAL_STATE.initialised) {
    return updateExternalData();
  }

  // If not, looks like it is the first time we've loaded the data.
  // Pull down the JSON object from the URL.
  const result = await getDataWithProgress(dataUrl.href);

  // Two possible formats for the data:
  // 1. A single JSON object with all the data.
  // 2. A JSON info object, that points to a list of files, each of which
  //    contains a different event state.

  if (
    !result.hasOwnProperty("numberOfStates") &&
    !result.hasOwnProperty("states")
  ) {
    // This is the first format, so just use the data.
    return toEventData(
      result,
      result.detectorGeometry,
      result.config,
      result.stateInfo,
    );
  }

  // This is the second format, so we need to load the data the final event state.
  const states = result.states;
  const numberOfStates = result.numberOfStates;

  // State files are looked up relative to the root URL. If that isn't set,
  // default to the folder holding the info file, so the files written by
  // /writeOutAllStates can be uploaded together (i.e. to one Gist) as they are.
  const rootUrl = result.root_url || new URL(".", dataUrl).href;

  // Get the last state.
  const lastState = states[numberOfStates - 1];
  const lastStateData = await getDataWithProgress(
    getStateUrl(lastState, rootUrl),
  );

  hepEVD_GLOBAL_STATE.state = {
    numberOfStates: numberOfStates,
    currentState: numberOfStates - 1,
    states: states,
    detectorGeometry: result.detectorGeometry,
    config: result.config,
    rootUrl: rootUrl,
  };

  // Set any citations, if they exist.
  if (result.hasOwnProperty("citation")) {
    hepEVD_GLOBAL_STATE.state.citation = result.citation;
    addCitation(result.citation.text, result.citation.url);
  }

  return toEventData(lastStateData, result.detectorGeometry, result.config);
}

/**
 * Get the URL of the info file in a Gist. That is always at the same place,
 * for the latest version of the Gist, so no GitHub API calls are needed.
 *
 * @param {string} gist - The Gist, as "<user>/<id>".
 * @returns {string} The raw URL of the Gist's eventDisplayInfo.json.
 */
function getGistInfoUrl(gist) {
  const match = gist.trim().match(/^([\w-]+)\/([0-9a-f]+)$/i);

  if (!match)
    throw new Error(`HepEVD: Expected a Gist as <user>/<id>, not ${gist}`);

  return `https://gist.githubusercontent.com/${match[1]}/${match[2]}/raw/eventDisplayInfo.json`;
}

// Top-level function to load data from the server or from a GitHub Gist URL.
export async function getData() {
  if (isRunningOnGitHubPages()) {
    // If there is a query string, then load the data from the URL in the query string.
    const urlParams = new URLSearchParams(window.location.search);
    const dataUrl = urlParams.get("data");

    if (dataUrl !== null) {
      return loadExternalData(dataUrl);
    }

    // A Gist, given as "<user>/<id>" (see tools/publish_gist.py).
    const gist = urlParams.get("gist");

    if (gist !== null) {
      return loadExternalData(getGistInfoUrl(gist));
    }

    return loadExternalData(
      "https://gist.githubusercontent.com/CrossR/2edd3622d13987d37ef3a4c02286207c/raw/80df485be9f2ca27aa2a8825dbdfdcd794363290/eventDisplayInfo.json",
    );
  } else {
    return loadServerData();
  }
}
