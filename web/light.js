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

export class LightDrawing {
  /**
   * @param {THREE.Group} group - The group to draw into.
   * @param {LightState} lightState - The light data to draw.
   */
  constructor(group, lightState) {
    this.state = lightState;
    const { x, y, z, xWidth, yWidth, zWidth } = lightState.detectors;
    const count = lightState.count;

    // The outlines: every box's edges, in one set of line segments.
    const unitEdges = new THREE.EdgesGeometry(new THREE.BoxGeometry(1, 1, 1))
      .attributes.position.array;
    const perBox = unitEdges.length;
    const positions = new Float32Array(count * perBox);

    this.matrices = new Float32Array(count * 16);
    const matrix = new THREE.Matrix4();

    for (let i = 0; i < count; i++) {
      const sx = Math.max(xWidth[i], MIN_WIDTH);
      const sy = Math.max(yWidth[i], MIN_WIDTH);
      const sz = Math.max(zWidth[i], MIN_WIDTH);

      for (let v = 0; v < perBox; v += 3) {
        positions[i * perBox + v] = x[i] + unitEdges[v] * sx;
        positions[i * perBox + v + 1] = y[i] + unitEdges[v + 1] * sy;
        positions[i * perBox + v + 2] = z[i] + unitEdges[v + 2] * sz;
      }

      matrix.makeScale(sx, sy, sz).setPosition(x[i], y[i], z[i]);
      matrix.toArray(this.matrices, i * 16);
    }

    // What an instance looks like when it is hidden: zero size.
    this.hidden = new Float32Array(16);
    this.hidden[15] = 1;

    const outlineGeometry = new THREE.BufferGeometry();
    outlineGeometry.setAttribute(
      "position",
      new THREE.BufferAttribute(positions, 3),
    );
    const outlineMaterial = threeDGeoMat.clone();
    outlineMaterial.transparent = true;
    outlineMaterial.opacity = 0.4;
    this.outline = new THREE.LineSegments(outlineGeometry, outlineMaterial);
    this.outline.frustumCulled = false;
    group.add(this.outline);

    // The filled boxes, which are coloured and shown per instance.
    this.boxes = new THREE.InstancedMesh(
      new THREE.BoxGeometry(1, 1, 1),
      new THREE.MeshBasicMaterial({
        transparent: true,
        opacity: 0.75,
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
   * Update the boxes to the current position of the light state: show those
   * with a response, coloured by it, and hide the rest.
   */
  update() {
    const values = this.state.values();
    const instanceMatrix = this.boxes.instanceMatrix.array;
    const instanceColour = this.boxes.instanceColor.array;

    for (let i = 0; i < this.state.count; i++) {
      const pe = values[i];

      if (pe > 0) {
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
