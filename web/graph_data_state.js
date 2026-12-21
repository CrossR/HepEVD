//
// Graph Data State
//
// The graphs of a state that are in one view (2D or 3D), and which of them
// are switched on.
//

import { buildGraphBuffers } from "./graph.js";
import { DEFAULT_HIT_CLASS } from "./constants.js";

export class GraphDataState {
  /**
   * @param {Array} graphs - The graphs, as sent by the server.
   * @param {string} hitDim - The view, "2D" or "3D".
   */
  constructor(graphs, hitDim) {
    this.hitDim = hitDim;

    // Only keep the graphs that have nodes in this view.
    this.graphs = graphs
      .map((graph, index) => ({
        graph,
        label: graph.label || `Graph ${index + 1}`,
      }))
      .filter(({ graph }) => this.#hitTypes(graph).size > 0);

    // They are all shown to start with.
    this.hidden = new Set();
  }

  /**
   * The hit types of a graph's nodes that are in this view.
   *
   * @param {Object} graph - The graph.
   * @returns {Set} The hit types.
   */
  #hitTypes(graph) {
    const { count, dim, hitType } = graph.nodes;
    const types = new Set();
    const get = (column, i) =>
      column.names[
        typeof column.index === "number" ? column.index : column.index[i]
      ];

    for (let i = 0; i < count; i++) {
      if (get(dim, i) === this.hitDim) types.add(get(hitType, i));
    }

    return types;
  }

  /**
   * How many graphs are there in this view?
   * @returns {number}
   */
  get length() {
    return this.graphs.length;
  }

  /**
   * The name of each graph, for the toggle buttons.
   * @returns {string[]}
   */
  get labels() {
    return this.graphs.map(({ label }) => label);
  }

  /**
   * The hit type of the first node in this view. Used to set the view up
   * when a graph is all there is.
   * @returns {string} The hit type.
   */
  get firstHitType() {
    const [first] = this.graphs;
    if (!first) return DEFAULT_HIT_CLASS;

    return this.#hitTypes(first.graph).values().next().value;
  }

  /**
   * Switch a graph on or off.
   * @param {number} index - The index of the graph in this view.
   */
  toggle(index) {
    if (this.hidden.has(index)) this.hidden.delete(index);
    else this.hidden.add(index);
  }

  /**
   * The buffers to draw, for every graph that is switched on.
   *
   * @param {HitTypeState} hitTypeState - Used to check hit types are active.
   * @returns {Array} The buffers of each graph (see buildGraphBuffers).
   */
  build(hitTypeState) {
    return this.graphs
      .filter((_, index) => !this.hidden.has(index))
      .map(({ graph }) => buildGraphBuffers(graph, this.hitDim, hitTypeState));
  }
}
