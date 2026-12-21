//
// State Format
//
// The server (and saved state files) send hits as a columnar "hit table":
// one array per field, rather than one object per hit. That is far smaller,
// and faster to parse. See writeHitTable in include/hits.h for the format.
//
// The rest of the web UI works with one object per hit, so these functions
// turn the tables back into those objects:
//
//   hit = {
//     id, energy,
//     position: { x, y, z, dim, hitType },
//     width?, label?, colour?,
//     properties?: [ [[name, type], value], ... ],
//   }

/**
 * Get a categorical column's value for a given hit.
 *
 * @param {Object} column - The column: { names, index }, where index is either
 *   one index for every hit, or an array with one per hit.
 * @param {number} i - The hit index.
 * @returns {string} The value for that hit.
 */
function categoricalValue(column, i) {
  return column.names[
    typeof column.index === "number" ? column.index : column.index[i]
  ];
}

/**
 * Turn a hit table back into an array of hit objects.
 *
 * Hits are given IDs from the prefix plus their index, so use a different
 * prefix for each table in a state, to keep the IDs unique.
 *
 * @param {Object} table - The hit table.
 * @param {string} idPrefix - The prefix for the hit IDs.
 * @returns {Array} The hits.
 */
export function decodeHitTable(table, idPrefix) {
  // Older saved files (e.g. the hosted demo) have one object per hit already.
  if (Array.isArray(table)) return table;

  const count = table.count;
  const hits = new Array(count);
  const { x, y, z, energy, width } = table;

  for (let i = 0; i < count; i++) {
    const hit = {
      id: idPrefix + i,
      position: {
        x: x[i],
        y: y[i],
        z: z[i],
        dim: categoricalValue(table.dim, i),
        hitType: categoricalValue(table.hitType, i),
      },
      energy: energy[i],
    };

    if (width) hit.width = { x: width.x[i], y: width.y[i], z: width.z[i] };

    if (table.label) {
      const label = categoricalValue(table.label, i);
      if (label !== "") hit.label = label;
    }

    if (table.colour) {
      const colour = categoricalValue(table.colour, i);
      if (colour !== "") hit.colour = colour;
    }

    hits[i] = hit;
  }

  // Properties are sparse: only the hits that have each one are listed.
  table.properties.forEach(({ name, type, index, value }) => {
    const key = [name, type];
    for (let k = 0; k < index.length; k++) {
      const hit = hits[index[k]];
      (hit.properties ??= []).push([key, value[k]]);
    }
  });

  return hits;
}

/**
 * Turn a particle table back into an array of particle objects, each with its
 * own array of hits.
 *
 * @param {Object} table - The particle table: { info, hits, offsets }.
 * @returns {Array} The particles.
 */
export function decodeParticleTable(table) {
  if (Array.isArray(table)) return table;

  const hits = decodeHitTable(table.hits, "p");

  return table.info.map((particle, i) => ({
    ...particle,
    hits: hits.slice(table.offsets[i], table.offsets[i + 1]),
  }));
}

/**
 * Turn a whole state (from /state, or a saved state file) back into the
 * objects the web UI uses.
 *
 * @param {Object} state - The state, as sent by the server.
 * @returns {Object} { name, mcTruth, hits, mcHits, particles, markers, images, light, graphs }
 */
export function decodeState(state) {
  return {
    name: state.name,
    mcTruth: state.mcTruth,
    hits: decodeHitTable(state.hits, "h"),
    mcHits: decodeHitTable(state.mcHits, "m"),
    particles: decodeParticleTable(state.particles),
    markers: state.markers ?? [],
    images: state.images ?? [],
    light: state.light ?? null,
    graphs: state.graphs ?? [],
  };
}
