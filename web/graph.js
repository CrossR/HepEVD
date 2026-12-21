//
// Graph Drawing
//
// Graphs are nodes and edges, which can be very large (tens of thousands of
// nodes, and many more edges), so everything is built as flat typed arrays and
// drawn as two objects per graph: one instanced mesh for all the nodes, and
// one set of line segments for all the edges. There is no object per node or
// edge, and a graph's data stays as the columns sent by the server (see
// include/graph.h).
//

import * as THREE from "three";

import { GRAPH_CONFIG } from "./constants.js";

/**
 * Get the index into a categorical column's names, for one item.
 *
 * @param {Object} column - The column: { names, index }, where index is either
 *   one index for every item, or an array with one per item.
 * @param {number} i - The item index.
 * @returns {number} The index into the names.
 */
function nameIndex(column, i) {
  return typeof column.index === "number" ? column.index : column.index[i];
}

/**
 * Turn each name of a categorical colour column into an [r, g, b] colour, using
 * the default for any that are empty.
 *
 * @param {Object|undefined} column - The colour column, if there is one.
 * @param {string} defaultColour - The colour to use if there is none.
 * @returns {Array} The [r, g, b] (0 to 1) for each name.
 */
function colourNames(column, defaultColour) {
  const colour = new THREE.Color();
  const names = column ? column.names : [""];

  return names.map((name) => {
    colour.set(name === "" ? defaultColour : name);
    return [colour.r, colour.g, colour.b];
  });
}

/**
 * Which nodes of a graph are in a view?
 *
 * @param {Object} graph - The graph, as sent by the server.
 * @param {string} hitDim - The view, "2D" or "3D".
 * @param {HitTypeState} hitTypeState - Used to check the hit type is active.
 * @returns {Object} { remap, kept }: the new index of each node in the view
 *   (or -1 if it isn't in it), and how many nodes are.
 */
function selectNodes(graph, hitDim, hitTypeState) {
  const { count, dim, hitType } = graph.nodes;

  // Check each name once, rather than every node.
  const dimOk = dim.names.map((name) => name === hitDim);
  const typeOk = hitType.names.map(
    (name) =>
      hitTypeState.activeTypes.size === 0 || hitTypeState.activeTypes.has(name),
  );

  const remap = new Int32Array(count).fill(-1);
  let kept = 0;
  for (let i = 0; i < count; i++) {
    if (dimOk[nameIndex(dim, i)] && typeOk[nameIndex(hitType, i)])
      remap[i] = kept++;
  }

  return { remap, kept };
}

/**
 * Build the arrays to draw a graph in a view: the nodes in the view, and the
 * edges between them. An edge is only drawn if both of its nodes are.
 *
 * @param {Object} graph - The graph, as sent by the server.
 * @param {string} hitDim - The view, "2D" or "3D".
 * @param {HitTypeState} hitTypeState - Used to check the hit type is active.
 * @returns {Object} { nodePositions, nodeColours, edgePositions, edgeColours },
 *   all Float32Arrays, with 3 values per node and 6 per edge (two points).
 */
export function buildGraphBuffers(graph, hitDim, hitTypeState) {
  const { x, y, z, colour } = graph.nodes;
  const { remap, kept } = selectNodes(graph, hitDim, hitTypeState);

  // The nodes.
  const nodePositions = new Float32Array(kept * 3);
  const nodeColours = new Float32Array(kept * 3);
  const nodeRGB = colourNames(colour, GRAPH_CONFIG.nodeColour);

  for (let i = 0; i < graph.nodes.count; i++) {
    const k = remap[i];
    if (k < 0) continue;

    nodePositions[k * 3] = x[i];
    nodePositions[k * 3 + 1] = y[i];
    nodePositions[k * 3 + 2] = z[i];
    nodeColours.set(nodeRGB[colour ? nameIndex(colour, i) : 0], k * 3);
  }

  // The edges, in the same order as in the graph. They are made as long as
  // they could be, then cut down to those that are in the view.
  const { source, target } = graph.edges;
  const edgeRGB = colourNames(graph.edges.colour, GRAPH_CONFIG.edgeColour);
  const edgePositions = new Float32Array(graph.edges.count * 6);
  const edgeColours = new Float32Array(graph.edges.count * 6);

  let drawn = 0;
  for (let i = 0; i < graph.edges.count; i++) {
    const from = remap[source[i]];
    const to = remap[target[i]];

    // Skip edges out of the view, and ones from a node to itself.
    if (from < 0 || to < 0 || from === to) continue;

    edgePositions.set(
      nodePositions.subarray(from * 3, from * 3 + 3),
      drawn * 6,
    );
    edgePositions.set(
      nodePositions.subarray(to * 3, to * 3 + 3),
      drawn * 6 + 3,
    );

    const rgb =
      edgeRGB[graph.edges.colour ? nameIndex(graph.edges.colour, i) : 0];
    edgeColours.set(rgb, drawn * 6);
    edgeColours.set(rgb, drawn * 6 + 3);
    drawn++;
  }

  return {
    nodePositions,
    nodeColours,
    edgePositions: edgePositions.slice(0, drawn * 6),
    edgeColours: edgeColours.slice(0, drawn * 6),
  };
}

/**
 * Draw graphs, from their buffers (see buildGraphBuffers).
 *
 * @param {THREE.Group} group - The group to draw into.
 * @param {Array} graphBuffers - The buffers of each graph to draw.
 * @param {string} hitDim - The view, "2D" or "3D".
 */
export function drawGraphs(group, graphBuffers, hitDim) {
  // 2D views are flat, so draw over the hits (which are in the same plane)
  // without depth testing, so the two don't fight.
  const is2D = hitDim === "2D";

  graphBuffers.forEach(
    ({ nodePositions, nodeColours, edgePositions, edgeColours }) => {
      // The edges...
      if (edgePositions.length > 0) {
        const geometry = new THREE.BufferGeometry();
        geometry.setAttribute(
          "position",
          new THREE.BufferAttribute(edgePositions, 3),
        );
        geometry.setAttribute(
          "color",
          new THREE.BufferAttribute(edgeColours, 3),
        );

        const edges = new THREE.LineSegments(
          geometry,
          new THREE.LineBasicMaterial({
            vertexColors: true,
            transparent: true,
            opacity: GRAPH_CONFIG.edgeOpacity,
            depthWrite: false,
            depthTest: !is2D,
          }),
        );
        edges.frustumCulled = false;
        edges.renderOrder = is2D ? 3 : 1;
        group.add(edges);
      }

      // ...and the nodes.
      const count = nodePositions.length / 3;
      if (count === 0) return;

      const size = GRAPH_CONFIG.nodeSize;
      const geometry =
        count > GRAPH_CONFIG.detailedNodeLimit
          ? new THREE.IcosahedronGeometry(size, 0)
          : new THREE.IcosahedronGeometry(size, 1);

      const nodes = new THREE.InstancedMesh(
        geometry,
        new THREE.MeshBasicMaterial({ depthTest: !is2D }),
        count,
      );

      // Write the matrices directly (just a translation each), as
      // setMatrixAt on every node is slow for a lot of them.
      const matrices = nodes.instanceMatrix.array;
      for (let i = 0; i < count; i++) {
        const offset = i * 16;
        matrices[offset] = 1;
        matrices[offset + 5] = 1;
        matrices[offset + 10] = 1;
        matrices[offset + 15] = 1;
        matrices[offset + 12] = nodePositions[i * 3];
        matrices[offset + 13] = nodePositions[i * 3 + 1];
        matrices[offset + 14] = nodePositions[i * 3 + 2];
      }
      nodes.instanceMatrix.needsUpdate = true;
      nodes.instanceColor = new THREE.InstancedBufferAttribute(nodeColours, 3);

      nodes.frustumCulled = false;
      nodes.renderOrder = is2D ? 4 : 2;
      group.add(nodes);
    },
  );
}
