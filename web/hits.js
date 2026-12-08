//
// Hit-based functions.
//

import * as THREE from "three";
import { Lut } from "three/addons/math/Lut.js";
import { LineMaterial } from "three/addons/lines/LineMaterial.js";
import { LineSegments2 } from "three/addons/lines/LineSegments2.js";
import { LineSegmentsGeometry } from "three/addons/lines/LineSegmentsGeometry.js";

import * as BufferGeometryUtils from "three/addons/utils/BufferGeometryUtils.js";
import {
  addColourMap,
  getCategoricalLutConf,
  getContinuousLutConf,
} from "./colourmaps.js";
import {
  BUTTON_ID,
  materialHit,
  materialParticle,
  trackLineMaterial,
} from "./constants.js";
import { HitDataState } from "./hit_data_state.js";
import { ParticleDataState } from "./particle_data_state.js";

/**
 * Draws a set of hits as a 3D mesh using Three.js.
 *
 * @param {THREE.Group} group - The group to which the hit mesh should be added.
 * @param {Array} hits - An array of hit objects, each with an x, y, and z position.
 * @param {Array} hitColours - An array of colour values, one for each hit.
 * @param {Object} hitConfig - An object containing configuration options for the hit mesh.
 */
export function drawHits(
  group,
  hits,
  hitColours,
  hitConfig = {},
  lutConfig = getContinuousLutConf(),
) {
  if (hits.length === 0) return;

  // Check if we are using colour, and set it up if we are.
  let usingColour = hitColours.length === hits.length;
  // Numeric colours go through the colour map, anything else (e.g. "Grey")
  // is used as a colour directly.
  let usingLut = hitColours.some((colour) => typeof colour === "number");

  const colourLut = new Lut("cooltowarm", 10);
  addColourMap(colourLut, lutConfig.name, lutConfig.size);

  if (usingColour && usingLut && lutConfig.style !== "categorical") {
    let minColourValue = Infinity;
    let maxColourValue = Number.NEGATIVE_INFINITY;
    hitColours.forEach((value) => {
      if (typeof value !== "number") return;
      if (value < minColourValue) minColourValue = value;
      if (value > maxColourValue) maxColourValue = value;
    });

    // Set to the maximum value between the calculated max, and the LUT default.
    colourLut.setMax(maxColourValue);
    colourLut.setMin(minColourValue);

    if (maxColourValue === minColourValue) usingColour = false;
  }

  // Group the hits based on their hit width, then we can draw them.
  // The colours are grouped alongside, so each hit keeps its own colour.
  const groupedHits = new Map();
  const round = (num) => Math.round(num * 10) / 10;

  hits.forEach((hit, index) => {
    const width = hit.width ?? { x: 1, y: 1, z: 1 };
    const key = `${round(width.x)},${round(width.y)},${round(width.z)}`;

    if (!groupedHits.has(key)) groupedHits.set(key, { hits: [], colours: [] });

    const hitGroup = groupedHits.get(key);
    hitGroup.hits.push(hit);
    hitGroup.colours.push(hitColours[index]);
  });

  // Start building the mesh.
  const renderHits = (hits, colours) => {
    const hitSize = hitConfig.hitSize;
    const hitWidth = hits[0].width ?? { x: 0, y: 0, z: 0 };
    const hitGeometry = new THREE.BoxGeometry(
      Math.max(hitWidth.x, hitSize),
      Math.max(hitWidth.y, hitSize),
      Math.max(hitWidth.z, hitSize),
    );
    const hitMaterial = hitConfig.materialHit ?? materialHit;
    const hitMesh = new THREE.InstancedMesh(
      hitGeometry,
      hitMaterial,
      hits.length,
    );

    const hitPositionMatrix = new THREE.Matrix4();
    const hitColour = new THREE.Color();

    hits.forEach(function (hit, index) {
      const pos = hit.position;
      hitPositionMatrix.setPosition(pos.x, pos.y, pos.z);

      hitMesh.setMatrixAt(index, hitPositionMatrix);

      if (hit.colour !== undefined && hit.colour !== "") {
        hitColour.set(hit.colour);
      } else if (usingColour && typeof colours[index] === "number") {
        hitColour.copy(colourLut.getColor(colours[index]));
      } else if (usingColour && colours[index] !== undefined) {
        hitColour.set(colours[index]);
      } else {
        hitColour.set(0x808080);
      }

      hitMesh.setColorAt(index, hitColour);
    });

    hitMesh.instanceMatrix.needsUpdate = true;
    hitMesh.instanceColor.needsUpdate = true;
    hitMesh.matrixAutoUpdate = false;
    hitMesh.renderOrder = hitConfig.renderOrder ?? 0;

    // Store the hits, so an instance ID can be mapped back to its hit.
    hitMesh.userData.hits = hits;

    group.add(hitMesh);
  };

  // Finally, go over the grouped hits and draw them.
  groupedHits.forEach((hitGroup) => {
    renderHits(hitGroup.hits, hitGroup.colours);
  });
}

/**
 * Draws particles on a given group element.
 *
 * @param {THREE.Group} group - The group to which the particles should be added.
 * @param {ParticleDataState} particleDataState - All the particle objects, to find absolute positions for colouring.
 * @param {HitDataState} hitDataState - An array of active hit properties, used for colouring.
 * @param {Object} hitConfig - An object containing configuration options for the hit mesh.
 */
export function drawParticles(
  group,
  particleDataState,
  hitDataState,
  hitConfig,
) {
  const particles = particleDataState.allParticles;
  const activeParticles = particleDataState.particles;
  const activeHitProps = hitDataState.activeProps;
  const hitPropMap = hitDataState.props;

  // Build up a map of particle to absolute index.
  // This lets the colouring be consistent regardless of
  // the currently applied filters.
  const absoluteIndices = new Map();
  particles.forEach((particle, index) => {
    absoluteIndices.set(particle.id, index);
  });

  const hits = activeParticles.map((particle) => {
    return particle.hits;
  });

  let lutToUse = getCategoricalLutConf();
  const filteredActiveHitProps = Array.from(activeHitProps).filter(
    (p) => p != BUTTON_ID.All,
  );

  const newestFirstHitProps = [...filteredActiveHitProps].reverse();

  // Swap to a continuous LUT if we have active hit properties.
  if (filteredActiveHitProps.length > 0) {
    lutToUse = getContinuousLutConf();
  }

  // Setup the colour map, incase we need it.
  const colourLut = new Lut("cooltowarm", 10);
  addColourMap(colourLut, lutToUse.name, lutToUse.size);

  // Particle colour is based on the absolute index of the particle, modulo the LUT size.
  // If there are multiple active hit properties, use that instead.
  const particleColours = activeParticles.flatMap((particle, _) => {
    return particle.hits.map((hit) => {
      if (
        particleDataState.highlightTargets.size > 0 &&
        !particleDataState.highlightTargets.has(particle.id)
      ) {
        return "Grey";
      }
      if (filteredActiveHitProps.length > 0) {
        // Use the most recently picked property that this hit has.
        const hitProps = hitPropMap.get(hit.id);
        const prop = newestFirstHitProps.find((p) => hitProps.has(p));
        return prop !== undefined ? hitProps.get(prop) : "Grey";
      }

      return colourLut.getColor(
        absoluteIndices.get(particle.id) % lutToUse.size,
      );
    });
  });

  // Set the hit config material to the particle material.
  hitConfig.materialHit = hitConfig.materialParticle ?? materialParticle;

  // We can now finally draw the hits.
  drawHits(group, hits.flat(), particleColours, hitConfig, lutToUse);

  // Do any final drawing of additional, particle-level properties.
  const trackParticles = activeParticles.filter(
    (particle) => particle.renderType === "Track",
  );
  if (trackParticles.length > 0) {
    drawTracks(group, trackParticles, hitConfig);
  }
}

// The track line width is in pixels, so keep the material's resolution in
// step with the window. Registered once, rather than on every draw.
window.addEventListener("resize", () => {
  trackLineMaterial.resolution.set(window.innerWidth, window.innerHeight);
});

/**
 * Draws tracks on a given group element.
 *
 * @param {THREE.Group} group - The group to which the particles should be added.
 * @param {Array} particles - An array of particle objects, each with an array of hits.
 */
export function drawTracks(group, particles) {
  if (particles.length === 0) return;

  // First approach: create segments that can be combined
  const allPositions = [];

  particles.forEach((particle) => {
    if (particle.hits.length < 2) return;

    // Convert hits to line segments (pairs of points)
    for (let i = 0; i < particle.hits.length - 1; i++) {
      const startHit = particle.hits[i];
      const endHit = particle.hits[i + 1];

      // Add start point
      allPositions.push(
        startHit.position.x,
        startHit.position.y,
        startHit.position.z,
      );

      // Add end point
      allPositions.push(
        endHit.position.x,
        endHit.position.y,
        endHit.position.z,
      );
    }
  });

  if (allPositions.length === 0) return;

  // Create line segments geometry and add all positions
  const geometry = new LineSegmentsGeometry();
  geometry.setPositions(allPositions);

  // Create a single line segments object for all tracks
  const lines = new LineSegments2(geometry, trackLineMaterial);

  // Add to the group
  group.add(lines);
}
