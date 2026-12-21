//
// Light Data State
//
// The light detectors of a state, and their responses over time. This has no
// drawing code (see light.js for that), just the maths: what each detector's
// response is for the whole event, or for one time bin.
//

// Don't make more bins than a slider can sensibly step through.
export const LIGHT_MAX_BINS = 5000;

// The time unit to assume, if the data doesn't say.
export const LIGHT_DEFAULT_TIME_UNIT = "us";

// The time bin width to start with when the times are in us, which is the same
// as the Pandora event display. A short event just has fewer bins.
export const LIGHT_DEFAULT_BIN_WIDTH = 50;

// For other units, the width isn't known, so aim for around this many bins.
const LIGHT_DEFAULT_BINS = 20;

/**
 * Round a number to one significant figure, e.g. 0.37 to 0.4 and 1234 to 1000.
 * @param {number} value - A positive number.
 * @returns {number} The rounded number.
 */
function roundToOneFigure(value) {
  const magnitude = 10 ** Math.floor(Math.log10(value));
  return Math.round(value / magnitude) * magnitude;
}

/**
 * Get the colour of a response, as a fraction (0 to 1) of the colour scale.
 * Pale yellow, through orange to red.
 *
 * @param {number} fraction - How far up the colour scale (clamped to 0 to 1).
 * @returns {number[]} The [r, g, b] colour, each from 0 to 1.
 */
export function lightColour(fraction) {
  const f = Number.isNaN(fraction) ? 1 : Math.min(Math.max(fraction, 0), 1);
  return [1, (237 - f * 122) / 255, (209 - f * 209) / 255];
}

export class LightState {
  /**
   * @param {Object} light - The light data, as sent by the server:
   *   { detectors: {x, y, z, xWidth, yWidth, zWidth}, samples: {detector, time, pe} }
   */
  constructor(light) {
    this.detectors = light.detectors;
    this.count = light.detectors.x.length;
    this.timeUnit = light.timeUnit || LIGHT_DEFAULT_TIME_UNIT;

    // Only keep the responses that can be drawn: a real time, and some light.
    const { detector, time, pe } = light.samples ?? {
      detector: [],
      time: [],
      pe: [],
    };
    const keep = [];
    for (let i = 0; i < time.length; i++) {
      if (
        Number.isFinite(time[i]) &&
        Number.isFinite(pe[i]) &&
        pe[i] > 0 &&
        detector[i] >= 0 &&
        detector[i] < this.count
      )
        keep.push(i);
    }

    this.sampleDetector = Int32Array.from(keep, (i) => detector[i]);
    this.sampleTime = Float64Array.from(keep, (i) => time[i]);
    this.samplePE = Float32Array.from(keep, (i) => pe[i]);

    // The response of each detector over the whole event.
    this.integrated = new Float32Array(this.count);
    this.minTime = Infinity;
    this.maxTime = -Infinity;
    this.maxIntegrated = 0;

    for (let i = 0; i < this.sampleTime.length; i++) {
      this.integrated[this.sampleDetector[i]] += this.samplePE[i];
      this.minTime = Math.min(this.minTime, this.sampleTime[i]);
      this.maxTime = Math.max(this.maxTime, this.sampleTime[i]);
    }
    for (let i = 0; i < this.count; i++)
      this.maxIntegrated = Math.max(this.maxIntegrated, this.integrated[i]);

    // How to show it: log or linear colours, and where in time we are
    // (0 is the whole event, 1 onwards are the time bins).
    this.log = true;
    this.position = 0;

    this.binWidth = 1;
    this.nBins = 0;
    this.bins = [];
    this.maxBinPE = 0;

    if (this.hasTime) this.setBinWidth(this.defaultBinWidth);
  }

  /**
   * The bin width to start with: 50 for microseconds, as in Pandora, or for
   * other units, whatever gives a reasonable number of bins.
   * @returns {number}
   */
  get defaultBinWidth() {
    const range = this.maxTime - this.minTime;
    if (!(range > 0)) return LIGHT_DEFAULT_BIN_WIDTH;

    // Microseconds start at the Pandora width, unless the event is so short
    // (e.g. a 15 us beam spill) that it would all be in one or two steps.
    if (this.timeUnit === LIGHT_DEFAULT_TIME_UNIT) {
      return range >= LIGHT_DEFAULT_BIN_WIDTH * 4
        ? LIGHT_DEFAULT_BIN_WIDTH
        : roundToOneFigure(range / LIGHT_DEFAULT_BINS);
    }

    return roundToOneFigure(range / LIGHT_DEFAULT_BINS);
  }

  /**
   * Are there any responses to step through in time?
   * @returns {boolean}
   */
  get hasTime() {
    return this.sampleTime.length > 0;
  }

  /**
   * Bin the responses into the given width time bins. A width that would
   * make too many bins is made wider.
   *
   * @param {number} width - The bin width, in the same unit as the times.
   * @returns {number} The width that was used.
   */
  setBinWidth(width) {
    if (!this.hasTime || !(width > 0) || !Number.isFinite(width))
      return this.binWidth;

    // Stay at the same time, rather than the same bin number, when the bins change.
    const start = this.timeRange?.[0];

    const range = this.maxTime - this.minTime;
    this.binWidth = Math.max(width, range / (LIGHT_MAX_BINS - 1));
    this.nBins = Math.floor(range / this.binWidth) + 1;

    // Sum the response of each detector in each bin, but only for those
    // that saw any light, as most detectors are dark in most bins.
    const sums = new Map();
    for (let i = 0; i < this.sampleTime.length; i++) {
      const bin = Math.min(
        Math.floor((this.sampleTime[i] - this.minTime) / this.binWidth),
        this.nBins - 1,
      );
      const key = bin * this.count + this.sampleDetector[i];
      sums.set(key, (sums.get(key) ?? 0) + this.samplePE[i]);
    }

    const perBin = Array.from({ length: this.nBins }, () => []);
    this.maxBinPE = 0;
    sums.forEach((pe, key) => {
      perBin[Math.floor(key / this.count)].push([key % this.count, pe]);
      this.maxBinPE = Math.max(this.maxBinPE, pe);
    });

    this.bins = perBin.map((entries) => ({
      detector: Int32Array.from(entries, (e) => e[0]),
      pe: Float32Array.from(entries, (e) => e[1]),
    }));

    this.position =
      start === undefined || start === null
        ? Math.min(this.position, this.nBins)
        : Math.min(
            Math.floor((start - this.minTime) / this.binWidth) + 1,
            this.nBins,
          );
    return this.binWidth;
  }

  /**
   * Move to a position: 0 is the whole event, 1 onwards are the time bins.
   *
   * @param {number} position - The position, which is clamped to the valid ones.
   */
  setPosition(position) {
    this.position = Math.min(Math.max(Math.round(position), 0), this.nBins);
  }

  /**
   * Step through the time bins, from the whole event to the first bin, and so
   * on. Going past the end wraps around to the first bin if looping.
   *
   * @param {number} delta - How many bins to step (negative for backwards).
   * @param {boolean} loop - Whether to wrap around the ends.
   */
  step(delta, loop = false) {
    if (this.nBins === 0) return;

    let next = this.position + delta;
    if (loop) {
      // Wrap within the bins themselves (1 to nBins), skipping the whole event.
      next = ((((next - 1) % this.nBins) + this.nBins) % this.nBins) + 1;
    }

    this.setPosition(next);
  }

  /**
   * The time range, [low, high), of the current time bin.
   * @returns {number[]|null} The range, or null when showing the whole event.
   */
  get timeRange() {
    if (this.position === 0) return null;

    const low = this.minTime + (this.position - 1) * this.binWidth;
    return [low, low + this.binWidth];
  }

  /**
   * The response of every detector for the current position.
   * @returns {Float32Array} The PE of each detector (zero for dark ones).
   */
  values() {
    if (this.position === 0) return this.integrated;

    const values = new Float32Array(this.count);
    const bin = this.bins[this.position - 1];
    for (let i = 0; i < bin.detector.length; i++)
      values[bin.detector[i]] = bin.pe[i];

    return values;
  }

  /**
   * The total PE of the current position.
   * @returns {number}
   */
  get totalPE() {
    let total = 0;
    this.values().forEach((pe) => (total += pe));
    return total;
  }

  /**
   * The PE at the top of the colour scale. This is fixed across the time bins
   * (their brightest response), so bins can be compared as you step through.
   * @returns {number}
   */
  get scale() {
    return this.position === 0 ? this.maxIntegrated : this.maxBinPE;
  }

  /**
   * How far up the colour scale a response is (0 to 1).
   *
   * @param {number} pe - The response.
   * @returns {number} The fraction.
   */
  fraction(pe) {
    const scale = this.scale;
    if (!(scale > 0)) return 0;

    const fraction = this.log ? Math.log1p(pe) / Math.log1p(scale) : pe / scale;
    return Math.min(Math.max(fraction, 0), 1);
  }
}
