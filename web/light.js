//
// Light Detector Drawing
//
// Draws the light detectors as boxes. Every detector gets an outline, so you
// can see where they all are, and a filled box coloured by its response,
// which is only shown while the detector has any light. Both are drawn
// all at once (not a mesh per detector), as there can be thousands.
//

import * as THREE from "three";

import { threeDGeoMat } from "./constants.js";
import { lightColour } from "./light_state.js";

// Detectors with no width in a direction (i.e. flat ones) would vanish.
const MIN_WIDTH = 0.1;

// Detectors that are tiny next to the spread of all the detectors (e.g. a
// point-like cell in a metres-wide detector) are drawn at least this fraction
// of that spread wide, so they can be seen at all.
const AUTO_MIN_FRACTION = 0.015;

// The range of the user size multiplier.
export const LIGHT_SIZE_MIN = 0.25;
export const LIGHT_SIZE_MAX = 10;

export const DEFAULT_BOX_OPACITY = 0.75;

export class LightDrawing {
  /**
   * @param {THREE.Group} group - The group to draw into.
   * @param {LightState} lightState - The light data to draw.
   */
  constructor(group, lightState) {
    this.state = lightState;
    const count = lightState.count;

    // The outlines: every box's edges, in one set of line segments.
    this.unitEdges = new THREE.EdgesGeometry(new THREE.BoxGeometry(1, 1, 1))
      .attributes.position.array;
    this.positions = new Float32Array(count * this.unitEdges.length);
    this.matrices = new Float32Array(count * 16);

    // The smallest a box is drawn, from the spread of the detectors.
    this.autoMinWidth = LightDrawing.autoMinWidth(lightState.detectors);
    this.sizeScale = 1;
    this.minFraction = 0;
    this.build();

    // What an instance looks like when it is hidden: zero size.
    this.hidden = new Float32Array(16);
    this.hidden[15] = 1;

    const outlineGeometry = new THREE.BufferGeometry();
    outlineGeometry.setAttribute(
      "position",
      new THREE.BufferAttribute(this.positions, 3),
    );
    const outlineMaterial = threeDGeoMat.clone();
    outlineMaterial.transparent = true;
    outlineMaterial.opacity = 0.6;
    this.outline = new THREE.LineSegments(outlineGeometry, outlineMaterial);
    this.outline.frustumCulled = false;
    group.add(this.outline);

    // The filled boxes, which are coloured and shown per instance.
    this.boxes = new THREE.InstancedMesh(
      new THREE.BoxGeometry(1, 1, 1),
      new THREE.MeshBasicMaterial({
        transparent: true,
        opacity: DEFAULT_BOX_OPACITY,
        depthWrite: false,
      }),
      count,
    );
    this.boxes.frustumCulled = false;
    this.boxes.setColorAt(0, new THREE.Color());
    group.add(this.boxes);

    this.update();
  }

  /**
   * A sensible smallest box size: a small fraction of the largest extent of
   * the detector centres.
   *
   * @param {Object} detectors - The detectors: {x, y, z, xWidth, yWidth, zWidth}.
   * @returns {number} The minimum width to draw a box at.
   */
  static autoMinWidth(detectors) {
    let extent = 0;
    for (const axis of ["x", "y", "z"]) {
      let low = Infinity;
      let high = -Infinity;
      for (let i = 0; i < detectors[axis].length; i++) {
        low = Math.min(low, detectors[axis][i]);
        high = Math.max(high, detectors[axis][i]);
      }
      if (high > low) extent = Math.max(extent, high - low);
    }

    return Math.max(MIN_WIDTH, extent * AUTO_MIN_FRACTION);
  }

  /**
   * Fill the outline positions and box matrices from the detector sizes, the
   * minimum size and the size multiplier.
   */
  build() {
    const { x, y, z, xWidth, yWidth, zWidth } = this.state.detectors;
    const perBox = this.unitEdges.length;
    const min = this.autoMinWidth;
    const matrix = new THREE.Matrix4();

    for (let i = 0; i < this.state.count; i++) {
      const sx = Math.max(xWidth[i], min) * this.sizeScale;
      const sy = Math.max(yWidth[i], min) * this.sizeScale;
      const sz = Math.max(zWidth[i], min) * this.sizeScale;

      for (let v = 0; v < perBox; v += 3) {
        this.positions[i * perBox + v] = x[i] + this.unitEdges[v] * sx;
        this.positions[i * perBox + v + 1] = y[i] + this.unitEdges[v + 1] * sy;
        this.positions[i * perBox + v + 2] = z[i] + this.unitEdges[v + 2] * sz;
      }

      matrix.makeScale(sx, sy, sz).setPosition(x[i], y[i], z[i]);
      matrix.toArray(this.matrices, i * 16);
    }
  }

  /**
   * Draw the boxes bigger or smaller than their natural (or minimum) size.
   *
   * @param {number} scale - The size multiplier (1 is as is).
   */
  setSizeScale(scale) {
    if (!(scale > 0) || !Number.isFinite(scale)) return;

    this.sizeScale = scale;
    this.build();
    this.outline.geometry.attributes.position.needsUpdate = true;
    this.update();
  }

  /**
   * Show or hide the outlines of every detector (not just those with light).
   * @param {boolean} show
   */
  setOutlineVisible(show) {
    this.outline.visible = show;
  }

  /**
   * Show or hide the filled boxes of the detectors with light.
   * @param {boolean} show
   */
  setBoxesVisible(show) {
    this.boxes.visible = show;
  }

  /**
   * How see-through the filled boxes are.
   * @param {number} opacity - From 0 (invisible) to 1 (solid).
   */
  setBoxOpacity(opacity) {
    this.boxes.material.opacity = Math.min(Math.max(opacity, 0), 1);
  }

  /**
   * Hide detectors that are dim: below this fraction of the colour scale.
   * @param {number} fraction - From 0 (show all) to 1.
   */
  setMinFraction(fraction) {
    this.minFraction = Math.min(Math.max(fraction, 0), 1);
    this.update();
  }

  /**
   * Update the boxes to the current position of the light state: show those
   * with a response, coloured by it, and hide the rest.
   */
  update() {
    const values = this.state.values();
    const instanceMatrix = this.boxes.instanceMatrix.array;
    const instanceColour = this.boxes.instanceColor.array;

    for (let i = 0; i < this.state.count; i++) {
      const pe = values[i];

      if (pe > 0 && this.state.fraction(pe) >= this.minFraction) {
        instanceMatrix.set(this.matrices.subarray(i * 16, i * 16 + 16), i * 16);
        instanceColour.set(lightColour(this.state.fraction(pe)), i * 3);
      } else {
        instanceMatrix.set(this.hidden, i * 16);
      }
    }

    this.boxes.instanceMatrix.needsUpdate = true;
    this.boxes.instanceColor.needsUpdate = true;
  }
}
