/*
 * Banner art: a slowly rotating dead planet in front of a nebula and a star field.
 *
 * Usage: <canvas data-space-banner="preset name"></canvas> inside a sized, positioned box.
 *
 * The sky is drawn once on the given canvas. The planet is drawn on a second, smaller canvas
 * that the script places above it, and only that one is redrawn while the planet turns.
 * Both are WebGL fragment shaders. Without WebGL the box keeps its CSS background.
 *
 * The drawing runs in a worker, which is started from the text of this same function, so that
 * compiling the shaders cannot hold up the page. Browsers without worker canvases draw on the
 * page's own thread.
 */
(function spaceBanner(root) {
  'use strict';

  var FRAME_INTERVAL = 1000 / 20;
  var MAX_PIXEL_RATIO = 1.5;
  /* The planet is drawn at this many pixels per CSS pixel and scaled down, unless that exceeds PLANET_PIXELS. */
  var PLANET_OVERSAMPLE = 2;
  var PLANET_PIXELS = 700000;
  /* A planet redraw slower than this many milliseconds means software rendering: the picture stays still. */
  var SLOW_FRAME = 12;
  /* Banners narrower than this many CSS pixels use the planetNarrow placement of a preset. */
  var NARROW_WIDTH = 560;
  /* Set to true to keep the planet still for visitors whose system asks for reduced motion. */
  var HONOR_REDUCED_MOTION = false;

  var VERTEX_SHADER = 'attribute vec2 aPos; void main() { gl_Position = vec4(aPos, 0.0, 1.0); }';

  var HASHES = [
    'float hash21(vec2 p) {',
    '  vec3 p3 = fract(vec3(p.xyx) * 0.1031);',
    '  p3 += dot(p3, p3.yzx + 33.33);',
    '  return fract((p3.x + p3.y) * p3.z);',
    '}',

    'vec2 hash22(vec2 p) {',
    '  vec3 p3 = fract(vec3(p.xyx) * vec3(0.1031, 0.1030, 0.0973));',
    '  p3 += dot(p3, p3.yzx + 33.33);',
    '  return fract((p3.xx + p3.yz) * p3.zy);',
    '}',

    'float hash31(vec3 p) {',
    '  p = fract(p * 0.1031);',
    '  p += dot(p, p.zyx + 31.32);',
    '  return fract((p.x + p.y) * p.z);',
    '}',

    'vec3 hash33(vec3 p) {',
    '  p = fract(p * vec3(0.1031, 0.1030, 0.0973));',
    '  p += dot(p, p.yxz + 33.33);',
    '  return fract((p.xxy + p.yxx) * p.zyx);',
    '}',

    'float bayer2(vec2 a) {',
    '  a = floor(a);',
    '  return fract(a.x / 2.0 + a.y * a.y * 0.75);',
    '}',

    /* Ordered dither to a few colour levels, or a faint noise that hides banding. */
    'vec3 finish(vec3 col, float levels) {',
    '  col = clamp(col, 0.0, 1.0);',
    '  if (levels > 0.0) {',
    '    vec2 cell = floor(gl_FragCoord.xy);',
    '    return floor(col * levels + bayer2(0.5 * cell) * 0.25 + bayer2(cell)) / levels;',
    '  }',
    '  return col + (hash21(gl_FragCoord.xy) - 0.5) / 255.0;',
    '}'
  ].join('\n');

  var SKY_UNIFORMS = ['uRes', 'uFs', 'uSeed', 'uSky', 'uNebA', 'uNebB', 'uNebC', 'uNebShape', 'uNebBias',
    'uStarGain', 'uGlare', 'uSun', 'uSunCol', 'uPoster'];

  var SKY_SHADER = [
    'precision highp float;',

    'uniform vec2 uRes;',
    'uniform float uFs;',
    'uniform float uSeed;',
    'uniform vec3 uSky;',
    'uniform vec3 uNebA;',
    'uniform vec3 uNebB;',
    'uniform vec3 uNebC;',
    'uniform vec4 uNebShape;',
    'uniform vec4 uNebBias;',
    'uniform float uStarGain;',
    'uniform vec4 uGlare[3];',
    'uniform vec3 uSun;',
    'uniform vec3 uSunCol;',
    'uniform float uPoster;',

    HASHES,

    'vec2 noise2(vec2 p) {',
    '  vec2 i = floor(p);',
    '  vec2 f = fract(p);',
    '  f = f * f * f * (f * (f * 6.0 - 15.0) + 10.0);',
    '  return mix(mix(hash22(i), hash22(i + vec2(1.0, 0.0)), f.x),',
    '             mix(hash22(i + vec2(0.0, 1.0)), hash22(i + vec2(1.0, 1.0)), f.x), f.y);',
    '}',

    'vec2 fbm2(vec2 p) {',
    '  vec2 sum = vec2(0.0);',
    '  float amp = 0.5;',
    '  for (int i = 0; i < 5; i++) {',
    '    sum += amp * noise2(p);',
    '    p = vec2(1.6 * p.x - 1.2 * p.y, 1.2 * p.x + 1.6 * p.y) + 11.7;',
    '    amp *= 0.5;',
    '  }',
    '  return sum;',
    '}',

    'vec3 nebula(vec2 p) {',
    '  float ca = cos(uNebShape.x);',
    '  float sa = sin(uNebShape.x);',
    '  vec2 q = vec2(ca * p.x + sa * p.y, ca * p.y - sa * p.x) * uNebShape.y;',
    '  q.y *= uNebShape.z;',
    '  q += uSeed * vec2(1.7, 0.9);',
    '  vec2 w = fbm2(q + vec2(3.1, 7.7)) - 0.48;',
    '  vec2 n = fbm2(q * 0.85 + w * 1.4 + vec2(0.0, 40.0));',
    '  float dust = fbm2(q * 1.9 - w * 0.9 + vec2(5.0, 21.0)).x;',
    '  float m1 = smoothstep(0.40, 0.68, n.x + dot(p, uNebBias.xy));',
    '  float m2 = smoothstep(0.40, 0.68, n.y + dot(p, uNebBias.zw));',
    '  vec3 col = uSky;',
    '  col = mix(col, uNebA, m1);',
    '  col = mix(col, uNebB, m2 * (1.0 - 0.45 * m1));',
    '  col += uNebC * m1 * m2;',
    '  col *= 0.30 + 0.70 * smoothstep(0.28, 0.62, dust);',
    '  return col * uNebShape.w;',
    '}',

    'vec3 starLayer(vec2 px, float cell, float prob, float rmin, float rmax, float seed) {',
    '  vec2 id = floor(px / cell);',
    '  float pick = hash21(id * 1.31 + seed + 7.0);',
    '  vec2 rnd = hash22(id + seed);',
    '  float s = hash21(id + seed + 19.0);',
    '  vec2 pos = (id + 0.2 + 0.6 * rnd) * cell;',
    '  float r = max(mix(rmin, rmax, s * s), 0.5 * uFs);',
    '  float a = 1.0 - smoothstep(r - 0.5 * uFs, r + 0.5 * uFs, length(px - pos));',
    '  vec3 tint = mix(vec3(1.0, 0.86, 0.72), vec3(0.78, 0.85, 1.0), rnd.x);',
    '  return mix(vec3(1.0), tint, 0.6) * a * mix(0.4, 1.0, s) * step(pick, prob);',
    '}',

    'vec3 stars(vec2 px) {',
    '  vec3 col = starLayer(px, 19.0, 0.55, 0.35, 0.7, 0.0) * 0.75;',
    '  col += starLayer(px + 5.0, 47.0, 0.6, 0.6, 1.0, 31.0);',
    '  col += starLayer(px + 9.0, 131.0, 0.5, 1.0, 1.5, 67.0);',
    '  return col * uStarGain;',
    '}',

    'vec3 glare(vec2 px) {',
    '  vec3 col = vec3(0.0);',
    '  for (int i = 0; i < 3; i++) {',
    '    vec4 g = uGlare[i];',
    '    float size = max(g.z, 0.001);',
    '    float d = length(px - g.xy);',
    '    vec3 tint = mix(vec3(0.74, 0.80, 1.0), vec3(1.0, 0.32, 0.22), g.w);',
    '    col += tint * (1.3 * exp(-d * d / (size * size)) + 0.3 * exp(-d / (size * 3.0))) * step(0.01, g.z);',
    '  }',
    '  return col;',
    '}',

    'vec3 sun(vec2 px) {',
    '  float d = length(px - uSun.xy) / max(uSun.z, 0.001);',
    '  float core = 1.0 - smoothstep(0.25, 0.6, d);',
    '  vec3 col = uSunCol * (0.6 * exp(-d * d * 0.2) + 0.3 / (1.0 + d * d * 0.16));',
    '  col += vec3(1.0, 0.45, 0.52) * exp(-d * d * 1.1) * 0.75;',
    '  col += vec3(1.0, 0.86, 0.9) * core * 0.8;',
    '  return col * step(0.01, uSun.z);',
    '}',

    'void main() {',
    '  vec2 px = gl_FragCoord.xy * uFs;',
    '  vec2 size = uRes * uFs;',
    '  vec2 p = (px - 0.5 * size) / size.y;',
    '  gl_FragColor = vec4(finish(nebula(p) + stars(px) + glare(px) + sun(px), uPoster), 1.0);',
    '}'
  ].join('\n');

  var PLANET_UNIFORMS = ['uPlanet', 'uFs', 'uBlur', 'uSeed', 'uBody', 'uKeyDir', 'uKeyCol', 'uFillDir', 'uFillCol', 'uRockA',
    'uRockB', 'uRelief', 'uGlow', 'uHaze', 'uPoster'];

  var PLANET_SHADER = [
    '#extension GL_OES_standard_derivatives : enable',
    'precision highp float;',

    'uniform vec3 uPlanet;',
    'uniform float uFs;',
    'uniform float uBlur;',
    'uniform float uSeed;',
    'uniform mat3 uBody;',
    'uniform vec3 uKeyDir;',
    'uniform vec3 uKeyCol;',
    'uniform vec3 uFillDir;',
    'uniform vec3 uFillCol;',
    'uniform vec3 uRockA;',
    'uniform vec3 uRockB;',
    'uniform vec4 uRelief;',
    'uniform vec4 uGlow;',
    'uniform vec4 uHaze;',
    'uniform float uPoster;',

    HASHES,

    /* Value noise: x is the value, yzw its gradient. */
    'vec4 noise3(vec3 p) {',
    '  vec3 i = floor(p);',
    '  vec3 f = fract(p);',
    '  vec3 u = f * f * f * (f * (f * 6.0 - 15.0) + 10.0);',
    '  vec3 du = 30.0 * f * f * (f * (f - 2.0) + 1.0);',
    '  float a = hash31(i);',
    '  float b = hash31(i + vec3(1.0, 0.0, 0.0));',
    '  float c = hash31(i + vec3(0.0, 1.0, 0.0));',
    '  float d = hash31(i + vec3(1.0, 1.0, 0.0));',
    '  float e = hash31(i + vec3(0.0, 0.0, 1.0));',
    '  float f1 = hash31(i + vec3(1.0, 0.0, 1.0));',
    '  float g = hash31(i + vec3(0.0, 1.0, 1.0));',
    '  float h = hash31(i + vec3(1.0, 1.0, 1.0));',
    '  float k1 = b - a;',
    '  float k2 = c - a;',
    '  float k3 = e - a;',
    '  float k4 = a - b - c + d;',
    '  float k5 = a - c - e + g;',
    '  float k6 = a - b - e + f1;',
    '  float k7 = b + c - a - d + e - f1 - g + h;',
    '  float v = a + k1 * u.x + k2 * u.y + k3 * u.z + k4 * u.x * u.y + k5 * u.y * u.z + k6 * u.z * u.x +',
    '            k7 * u.x * u.y * u.z;',
    '  vec3 dv = du * vec3(k1 + k4 * u.y + k6 * u.z + k7 * u.y * u.z,',
    '                      k2 + k5 * u.z + k4 * u.x + k7 * u.z * u.x,',
    '                      k3 + k6 * u.x + k5 * u.y + k7 * u.x * u.y);',
    '  return vec4(v, dv);',
    '}',

    /*
     * In the functions below "blur" is the width of one screen pixel, measured in the units of the
     * pattern. Detail finer than a pixel would flicker while the planet turns, so noise octaves fade
     * out and crater walls and rims are widened as they approach that width.
     */
    'vec4 fbm3(vec3 p, float blur) {',
    '  vec4 sum = vec4(0.0);',
    '  float amp = 0.5;',
    '  float freq = 1.0;',
    '  for (int i = 0; i < 3; i++) {',
    '    vec4 n = noise3(p * freq + float(i) * 7.3);',
    '    float keep = 1.0 - smoothstep(0.2, 0.5, blur * freq);',
    '    sum += vec4(amp * mix(0.5, n.x, keep), amp * freq * keep * n.yzw);',
    '    amp *= 0.5;',
    '    freq *= 2.03;',
    '  }',
    '  return sum;',
    '}',

    /* Slope of one layer of craters. Each crater is a flat bowl with a raised rim. */
    'vec3 craters(vec3 q, float scale, float seed, float blur) {',
    '  vec3 p = q * scale;',
    '  vec3 base = floor(p - 0.5);',
    '  vec3 grad = vec3(0.0);',
    '  for (int i = 0; i < 8; i++) {',
    '    float n = float(i);',
    '    vec3 cell = base + vec3(mod(n, 2.0), mod(floor(n * 0.5), 2.0), floor(n * 0.25));',
    '    vec3 rnd = hash33(cell + seed);',
    '    float s = hash31(cell * 1.37 + seed + 9.0);',
    '    float rad = mix(0.13, 0.36, s * s);',
    '    vec3 v = p - cell - rnd;',
    '    float len = max(length(v), 0.0001);',
    '    float x = len / rad;',
    '    float soft = blur / rad;',
    '    float reach = max(0.19, 2.0 * soft);',
    '    float t = clamp((x - 0.81 + reach) / (2.0 * reach), 0.0, 1.0);',
    '    float wall = 6.0 * t * (1.0 - t) / (2.0 * reach);',
    '    float spread = max(0.0225, 4.5 * soft * soft);',
    '    float t2 = clamp((x - 1.15) / 0.25, 0.0, 1.0);',
    '    float fade = 1.0 - t2 * t2 * (3.0 - 2.0 * t2);',
    '    float bump = exp(-(x - 1.0) * (x - 1.0) / spread);',
    '    float rim = bump * (2.0 * (1.0 - x) / spread) * fade - bump * 6.0 * t2 * (1.0 - t2) / 0.25;',
    '    float keep = smoothstep(1.5, 4.0, 1.0 / max(soft, 0.0001));',
    '    grad += mix(0.5, 1.0, fract(s * 57.31)) * 0.36 * keep * (rim + wall) * (v / len);',
    '  }',
    '  return grad;',
    '}',

    /* Slope of the surface in the frame of the planet (xyz) and the rock tone (w). */
    'vec4 terrain(vec3 q, float blur) {',
    '  vec3 stretch = vec3(1.0, uRelief.w, 1.0);',
    '  float wide = blur * max(1.0, uRelief.w);',
    '  vec4 base = fbm3(q * stretch * 2.1 + uSeed, wide * 2.1);',
    '  vec4 fine = fbm3(q * 9.0 + 17.0 + uSeed, blur * 9.0);',
    '  vec3 grad = 0.05 * 2.1 * stretch * base.yzw + 0.02 * 9.0 * fine.yzw;',
    '  if (uRelief.y > 0.0) {',
    '    vec4 r = fbm3(q * stretch * 3.7 + 31.0 + uSeed, wide * 3.7);',
    '    float fold = 2.0 * r.x - 1.0;',
    '    grad -= uRelief.y * 0.03 * 4.0 * (1.0 - abs(fold)) * sign(fold) * 3.7 * stretch * r.yzw;',
    '  }',
    '  if (uRelief.x > 0.0) {',
    '    grad += uRelief.x * (craters(q, 2.7, 11.0 + uSeed, blur * 2.7) +',
    '                         craters(q, 4.7, 23.0 + uSeed, blur * 4.7) +',
    '                         craters(q, 8.3, 37.0 + uSeed, blur * 8.3));',
    '  }',
    '  return vec4(grad, clamp(base.x * 2.0 - 0.4 + (fine.x - 0.44) * 1.0, 0.0, 1.0));',
    '}',

    'vec3 planet(vec2 d) {',
    '  vec3 n = vec3(d, sqrt(max(1.0 - dot(d, d), 0.0)));',
    '  vec3 q = uBody * n;',
    '  vec4 ground = terrain(q, uBlur / uPlanet.z / sqrt(max(n.z, 0.05)));',
    '  vec3 slope = ground.xyz - q * dot(q, ground.xyz);',
    '  vec3 g = (slope * uBody) * uRelief.z;',
    '  vec3 nb = normalize(n - g);',
    '  float day = smoothstep(-0.06, 0.10, dot(n, uKeyDir));',
    '  float key = max(dot(nb, uKeyDir), 0.0) * day;',
    '  float fill = max(dot(nb, uFillDir), 0.0);',
    '  vec3 col = mix(uRockB, uRockA, ground.w) * (uKeyCol * key + uFillCol * fill);',
    '  vec3 lt = normalize(uKeyDir - n * dot(n, uKeyDir) + vec3(0.0001));',
    '  float facing = dot(-g, lt);',
    /* The edge of the rim glow is widened to at least a pixel, or it would crawl. */
    '#ifdef GL_OES_standard_derivatives',
    '  float ramp = 0.7 * fwidth(facing);',
    '#else',
    '  float ramp = 0.0;',
    '#endif',
    '  col += uGlow.rgb * uGlow.a * smoothstep(0.16 - ramp, 0.5 + ramp, facing) * (0.35 + 0.65 * n.z);',
    '  return col;',
    '}',

    /* Premultiplied alpha: the canvas lies above the sky. */
    'void main() {',
    '  vec2 px = gl_FragCoord.xy * uFs;',
    '  vec2 d = (px - uPlanet.xy) / uPlanet.z;',
    '  float r = length(d);',
    '  float edge = uFs / uPlanet.z;',
    '  float cover = clamp((1.0 - r) / edge + 0.5, 0.0, 1.0);',
    '  if (uPoster > 0.0) {',
    '    cover = step(0.5, cover);',
    '  }',
    '  vec3 col = finish(planet(d * min(1.0, 0.9995 / max(r, 0.0001))), uPoster) * cover;',
    '  float outside = (r - 1.0) * uPlanet.z;',
    '  float lit = smoothstep(-0.25, 0.45, dot(vec3(d / max(r, 0.0001), 0.0), uKeyDir));',
    '  float band = outside > 0.0 ? exp(-outside / 2.2) : exp(outside / 5.0);',
    '  col += uHaze.rgb * uHaze.a * lit * band;',
    '  gl_FragColor = vec4(col, cover);',
    '}'
  ].join('\n');

  /*
   * Positions are fractions of the banner: x of its width, y of its height from the top.
   * Radii are fractions of the banner height. Directions point toward the light, z toward the viewer.
   */
  var PRESETS = {
    redsun: {
      seed: 3.0,
      sky: [0.030, 0.008, 0.050],
      nebA: [0.46, 0.035, 0.055],
      nebB: [0.085, 0.050, 0.50],
      nebC: [0.20, 0.02, 0.20],
      nebShape: [-0.55, 1.5, 2.4, 1.0],
      nebBias: [0.10, 0.16, -0.12, -0.16],
      starGain: 1.0,
      glare: [[0.56, 0.30, 2.6, 0.0], [0.36, 0.72, 2.2, 0.0]],
      planet: [0.80, 0.52, 0.40],
      planetNarrow: [0.80, 0.40, 0.31],
      sun: [112, 1.0, 0.105],
      sunCol: [0.95, 0.10, 0.10],
      period: 170,
      tilt: [0.30, -0.35],
      keyDir: [-0.33, 0.83, -0.10],
      keyCol: [0.80, 0.12, 0.09],
      fillDir: [-0.45, 0.35, 0.82],
      fillCol: [0.46, 0.40, 0.31],
      rockA: [0.50, 0.40, 0.25],
      rockB: [0.21, 0.16, 0.12],
      relief: [1.0, 0.25, 0.8, 1.0],
      glow: [0.95, 0.12, 0.09, 1.0],
      haze: [0.0, 0.0, 0.0, 0.0]
    },
    horizon: {
      seed: 8.0,
      sky: [0.012, 0.010, 0.050],
      nebA: [0.30, 0.055, 0.48],
      nebB: [0.065, 0.065, 0.50],
      nebC: [0.10, 0.02, 0.16],
      nebShape: [0.5, 1.4, 2.0, 1.0],
      nebBias: [0.10, -0.05, 0.02, 0.10],
      starGain: 1.0,
      glare: [[0.83, 0.26, 2.4, 1.0], [0.93, 0.66, 2.2, 0.0]],
      planet: [0.06, 3.02, 2.80],
      sun: null,
      sunCol: [0.0, 0.0, 0.0],
      period: 1500,
      tilt: [0.5, 0.9],
      keyDir: [0.30, 0.50, -0.81],
      keyCol: [1.7, 1.5, 1.15],
      fillDir: [-0.2, 0.3, 0.93],
      fillCol: [0.10, 0.08, 0.12],
      rockA: [0.66, 0.57, 0.42],
      rockB: [0.36, 0.28, 0.20],
      relief: [0.3, 1.5, 0.7, 1.8],
      glow: [0.0, 0.0, 0.0, 0.0],
      haze: [0.22, 0.52, 0.56, 0.45]
    },
    halfmoon: {
      seed: 5.0,
      sky: [0.014, 0.010, 0.036],
      nebA: [0.22, 0.035, 0.20],
      nebB: [0.055, 0.045, 0.34],
      nebC: [0.08, 0.01, 0.10],
      nebShape: [-0.4, 1.3, 2.2, 0.9],
      nebBias: [-0.06, 0.10, 0.10, -0.08],
      starGain: 1.0,
      glare: [[0.52, 0.24, 2.4, 0.0], [0.30, 0.66, 2.0, 1.0]],
      planet: [0.80, 0.52, 0.41],
      sun: null,
      sunCol: [0.0, 0.0, 0.0],
      period: 200,
      tilt: [0.25, 0.3],
      keyDir: [-0.80, 0.34, 0.22],
      keyCol: [1.12, 1.05, 0.96],
      fillDir: [0.5, -0.2, 0.84],
      fillCol: [0.075, 0.055, 0.11],
      rockA: [0.60, 0.56, 0.50],
      rockB: [0.31, 0.29, 0.27],
      relief: [1.0, 0.2, 0.8, 1.0],
      glow: [0.0, 0.0, 0.0, 0.0],
      haze: [0.0, 0.0, 0.0, 0.0]
    },
    deepfield: {
      seed: 12.0,
      sky: [0.028, 0.008, 0.050],
      nebA: [0.48, 0.035, 0.07],
      nebB: [0.085, 0.050, 0.52],
      nebC: [0.22, 0.02, 0.22],
      nebShape: [-0.5, 1.25, 2.3, 0.95],
      nebBias: [0.05, 0.14, -0.08, -0.14],
      starGain: 1.15,
      glare: [[0.50, 0.26, 2.8, 0.0], [0.90, 0.70, 2.4, 0.0], [0.30, 0.74, 2.0, 0.0]],
      planet: [0.72, 0.56, 0.20],
      sun: [105, 1.02, 0.07],
      sunCol: [0.95, 0.10, 0.10],
      period: 110,
      tilt: [0.30, -0.35],
      keyDir: [-0.26, 0.86, -0.10],
      keyCol: [0.80, 0.12, 0.09],
      fillDir: [-0.45, 0.35, 0.82],
      fillCol: [0.46, 0.40, 0.31],
      rockA: [0.50, 0.40, 0.25],
      rockB: [0.21, 0.16, 0.12],
      relief: [1.0, 0.25, 0.8, 1.0],
      glow: [0.95, 0.12, 0.09, 1.0],
      haze: [0.0, 0.0, 0.0, 0.0]
    }
  };

  PRESETS.vga = copyPreset(PRESETS.redsun);
  PRESETS.vga.pixel = 2;
  PRESETS.vga.poster = 7;

  function copyPreset(source) {
    var copy = {};
    var key;
    for (key in source) {
      if (Object.prototype.hasOwnProperty.call(source, key)) {
        copy[key] = source[key];
      }
    }
    return copy;
  }

  function normalize(v) {
    var length = Math.sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
    return [v[0] / length, v[1] / length, v[2] / length];
  }

  function multiply(a, b) {
    var out = [];
    var row;
    var column;
    for (row = 0; row < 3; row++) {
      for (column = 0; column < 3; column++) {
        out.push(a[row * 3] * b[column] + a[row * 3 + 1] * b[3 + column] + a[row * 3 + 2] * b[6 + column]);
      }
    }
    return out;
  }

  /* Row-major matrix that takes a view-space direction into the frame of the spinning planet. */
  function bodyMatrix(spin, tilt) {
    var cx = Math.cos(tilt[0]);
    var sx = Math.sin(tilt[0]);
    var cz = Math.cos(tilt[1]);
    var sz = Math.sin(tilt[1]);
    var cy = Math.cos(spin);
    var sy = Math.sin(spin);
    var rx = [1, 0, 0, 0, cx, -sx, 0, sx, cx];
    var rz = [cz, -sz, 0, sz, cz, 0, 0, 0, 1];
    var ry = [cy, 0, sy, 0, 1, 0, -sy, 0, cy];
    return multiply(ry, multiply(rx, rz));
  }

  function nextFrame(callback) {
    if (root.requestAnimationFrame) {
      return root.requestAnimationFrame(callback);
    }
    return root.setTimeout(function () {
      callback(root.performance.now());
    }, FRAME_INTERVAL);
  }

  function cancelFrame(request) {
    if (root.requestAnimationFrame) {
      root.cancelAnimationFrame(request);
    } else {
      root.clearTimeout(request);
    }
  }

  /* One canvas with one shader program. onReady runs once the program can be used. */
  function Layer(canvas, fragmentSource, uniformNames) {
    this.canvas = canvas;
    this.fragmentSource = fragmentSource;
    this.uniformNames = uniformNames;
    this.gl = null;
    this.program = null;
    this.fragment = null;
    this.parallel = null;
    this.uniforms = {};
    this.ready = false;
    this.onReady = null;
    this.width = 0;
    this.height = 0;

    var self = this;
    this.poll = function () {
      self.finish();
    };
    canvas.addEventListener('webglcontextlost', function (event) {
      event.preventDefault();
      self.ready = false;
    });
    canvas.addEventListener('webglcontextrestored', function () {
      self.begin();
    });
  }

  /* Starts compiling. Returns false when WebGL cannot be used. */
  Layer.prototype.begin = function () {
    var options = {
      alpha: true,
      premultipliedAlpha: true,
      antialias: false,
      depth: false,
      stencil: false,
      preserveDrawingBuffer: true,
      powerPreference: 'low-power'
    };
    var gl = this.canvas.getContext('webgl', options) || this.canvas.getContext('experimental-webgl', options);
    if (!gl) {
      return false;
    }
    var precision = gl.getShaderPrecisionFormat(gl.FRAGMENT_SHADER, gl.HIGH_FLOAT);
    if (!precision || precision.precision === 0) {
      return false;
    }

    this.gl = gl;
    this.ready = false;
    this.width = 0;
    this.height = 0;
    this.parallel = gl.getExtension('KHR_parallel_shader_compile');
    gl.getExtension('OES_standard_derivatives');

    var vertex = gl.createShader(gl.VERTEX_SHADER);
    gl.shaderSource(vertex, VERTEX_SHADER);
    gl.compileShader(vertex);
    this.fragment = gl.createShader(gl.FRAGMENT_SHADER);
    gl.shaderSource(this.fragment, this.fragmentSource);
    gl.compileShader(this.fragment);
    this.program = gl.createProgram();
    gl.attachShader(this.program, vertex);
    gl.attachShader(this.program, this.fragment);
    gl.linkProgram(this.program);
    this.finish();
    return true;
  };

  /* Waits for the compiler without blocking where the browser allows that. */
  Layer.prototype.finish = function () {
    var gl = this.gl;
    var index;
    if (!gl || gl.isContextLost()) {
      return;
    }
    if (this.parallel && !gl.getProgramParameter(this.program, this.parallel.COMPLETION_STATUS_KHR)) {
      root.setTimeout(this.poll, 40);
      return;
    }
    if (!gl.getProgramParameter(this.program, gl.LINK_STATUS)) {
      if (root.console) {
        root.console.warn('space-banner: ' + gl.getShaderInfoLog(this.fragment) + gl.getProgramInfoLog(this.program));
      }
      return;
    }
    gl.useProgram(this.program);

    var buffer = gl.createBuffer();
    gl.bindBuffer(gl.ARRAY_BUFFER, buffer);
    gl.bufferData(gl.ARRAY_BUFFER, new Float32Array([-1, -1, 3, -1, -1, 3]), gl.STATIC_DRAW);
    var position = gl.getAttribLocation(this.program, 'aPos');
    gl.enableVertexAttribArray(position);
    gl.vertexAttribPointer(position, 2, gl.FLOAT, false, 0, 0);

    this.uniforms = {};
    for (index = 0; index < this.uniformNames.length; index++) {
      this.uniforms[this.uniformNames[index]] = gl.getUniformLocation(this.program, this.uniformNames[index]);
    }
    this.ready = true;
    if (this.onReady) {
      this.onReady();
    }
  };

  /* Sizes the drawing buffer. Returns the number of CSS pixels per drawn pixel. */
  Layer.prototype.resize = function (cssWidth, cssHeight, ratio) {
    var width = Math.max(1, Math.round(cssWidth * ratio));
    var height = Math.max(1, Math.round(cssHeight * ratio));
    if (width !== this.width || height !== this.height) {
      this.width = width;
      this.height = height;
      this.canvas.width = width;
      this.canvas.height = height;
      this.gl.viewport(0, 0, width, height);
    }
    return cssWidth / width;
  };

  Layer.prototype.draw = function () {
    this.gl.drawArrays(this.gl.TRIANGLES, 0, 3);
  };

  /*
   * Draws one banner on a sky canvas and a planet canvas. It needs no document, so it runs in a
   * worker as well as on a page. notify('sky') and notify('planet') report the first pictures.
   *
   * The geometry is measured by the page, in CSS pixels with y from the top of the banner:
   * width, height, ratio (drawn pixels per CSS pixel), circle [x, y, radius] of the planet and
   * box [left, top, right, bottom] of the planet canvas.
   */
  function Renderer(skyCanvas, planetCanvas, preset, still, notify) {
    this.preset = preset;
    this.still = still;
    this.notify = notify;
    this.geometry = null;
    this.visible = true;
    this.request = 0;
    this.lastFrame = 0;
    this.measured = false;
    this.oversample = PLANET_OVERSAMPLE;
    this.skyShown = false;
    this.planetShown = false;
    this.sky = new Layer(skyCanvas, SKY_SHADER, SKY_UNIFORMS);
    this.planet = new Layer(planetCanvas, PLANET_SHADER, PLANET_UNIFORMS);

    var self = this;
    this.onFrame = function (now) {
      self.frame(now);
    };
    this.sky.onReady = function () {
      self.redraw();
      root.setTimeout(function () {
        self.planet.begin();
      }, 0);
    };
    this.planet.onReady = function () {
      self.redraw();
    };
  }

  Renderer.prototype.begin = function () {
    return this.sky.begin();
  };

  Renderer.prototype.handle = function (message) {
    if (message.type === 'layout') {
      this.geometry = message.geometry;
      this.redraw();
    } else if (message.type === 'run') {
      this.visible = message.on;
      if (this.visible) {
        this.start();
      } else {
        this.stop();
      }
    }
  };

  Renderer.prototype.redraw = function () {
    if (!this.geometry) {
      return;
    }
    if (this.sky.ready) {
      this.drawSky();
      if (!this.skyShown) {
        this.skyShown = true;
        this.notify('sky');
      }
    }
    if (this.planet.ready && this.placePlanet()) {
      if (!this.planetShown) {
        this.planetShown = true;
        this.notify('planet');
      }
      this.start();
    }
  };

  Renderer.prototype.drawSky = function () {
    var layer = this.sky;
    var gl = layer.gl;
    var u = layer.uniforms;
    var preset = this.preset;
    var geometry = this.geometry;
    var circle = geometry.circle;

    var fs = layer.resize(geometry.width, geometry.height, geometry.ratio);
    gl.uniform2f(u.uRes, layer.width, layer.height);
    gl.uniform1f(u.uFs, fs);
    gl.uniform1f(u.uSeed, preset.seed);
    gl.uniform3fv(u.uSky, preset.sky);
    gl.uniform3fv(u.uNebA, preset.nebA);
    gl.uniform3fv(u.uNebB, preset.nebB);
    gl.uniform3fv(u.uNebC, preset.nebC);
    gl.uniform4fv(u.uNebShape, preset.nebShape);
    gl.uniform4fv(u.uNebBias, preset.nebBias);
    gl.uniform1f(u.uStarGain, preset.starGain);
    gl.uniform3fv(u.uSunCol, preset.sunCol);
    gl.uniform1f(u.uPoster, preset.poster || 0);

    var glare = [];
    var index;
    var star;
    for (index = 0; index < 3; index++) {
      star = preset.glare[index];
      if (star) {
        glare.push(star[0] * geometry.width, (1 - star[1]) * geometry.height, star[2], star[3]);
      } else {
        glare.push(0, 0, 0, 0);
      }
    }
    gl.uniform4fv(u.uGlare, glare);

    if (preset.sun) {
      var angle = preset.sun[0] * Math.PI / 180;
      gl.uniform3f(u.uSun, circle[0] + Math.cos(angle) * circle[2] * preset.sun[1],
        geometry.height - circle[1] + Math.sin(angle) * circle[2] * preset.sun[1], preset.sun[2] * geometry.height);
    } else {
      gl.uniform3f(u.uSun, 0, 0, 0);
    }
    layer.draw();
  };

  /* Sizes the planet canvas and draws it. Returns false when the planet lies outside the banner. */
  Renderer.prototype.placePlanet = function () {
    var layer = this.planet;
    var gl = layer.gl;
    var u = layer.uniforms;
    var preset = this.preset;
    var circle = this.geometry.circle;
    var box = this.geometry.box;
    if (box[2] <= box[0] || box[3] <= box[1]) {
      this.stop();
      return false;
    }

    var ratio = this.geometry.ratio;
    if (!preset.pixel && (box[2] - box[0]) * (box[3] - box[1]) * this.oversample * this.oversample <= PLANET_PIXELS) {
      ratio = Math.max(ratio, this.oversample);
    }
    var fs = layer.resize(box[2] - box[0], box[3] - box[1], ratio);
    gl.uniform3f(u.uPlanet, circle[0] - box[0], box[3] - circle[1], circle[2]);
    gl.uniform1f(u.uFs, fs);
    gl.uniform1f(u.uBlur, 1 / this.geometry.ratio);
    gl.uniform1f(u.uSeed, preset.seed);
    gl.uniform3fv(u.uKeyDir, normalize(preset.keyDir));
    gl.uniform3fv(u.uKeyCol, preset.keyCol);
    gl.uniform3fv(u.uFillDir, normalize(preset.fillDir));
    gl.uniform3fv(u.uFillCol, preset.fillCol);
    gl.uniform3fv(u.uRockA, preset.rockA);
    gl.uniform3fv(u.uRockB, preset.rockB);
    gl.uniform4fv(u.uRelief, preset.relief);
    gl.uniform4fv(u.uGlow, preset.glow);
    gl.uniform4fv(u.uHaze, preset.haze);
    gl.uniform1f(u.uPoster, preset.poster || 0);

    this.drawPlanet();
    if (!this.measured) {
      this.measured = true;
      if (Math.min(this.planetFrameTime(), this.planetFrameTime()) > SLOW_FRAME) {
        if (this.oversample > 1) {
          this.oversample = 1;
          this.measured = false;
          return this.placePlanet();
        }
        this.still = true;
        this.stop();
      }
    }
    return true;
  };

  Renderer.prototype.drawPlanet = function () {
    var layer = this.planet;
    var spin = this.still ? 0 : -2 * Math.PI * (root.performance.now() / 1000) / this.preset.period;
    var body = bodyMatrix(spin, this.preset.tilt);
    layer.gl.uniformMatrix3fv(layer.uniforms.uBody, false, [body[0], body[3], body[6], body[1], body[4], body[7],
      body[2], body[5], body[8]]);
    layer.draw();
  };

  /* Milliseconds one planet redraw takes. Reading a pixel back makes the draw finish first. */
  Renderer.prototype.planetFrameTime = function () {
    var gl = this.planet.gl;
    var pixel = new Uint8Array(4);
    gl.readPixels(0, 0, 1, 1, gl.RGBA, gl.UNSIGNED_BYTE, pixel);
    var start = root.performance.now();
    this.drawPlanet();
    gl.readPixels(0, 0, 1, 1, gl.RGBA, gl.UNSIGNED_BYTE, pixel);
    return root.performance.now() - start;
  };

  Renderer.prototype.frame = function (now) {
    this.request = nextFrame(this.onFrame);
    if (now - this.lastFrame < FRAME_INTERVAL || !this.planet.ready) {
      return;
    }
    this.lastFrame = now;
    this.drawPlanet();
  };

  Renderer.prototype.start = function () {
    if (this.request === 0 && this.planetShown && this.visible && !this.still) {
      this.request = nextFrame(this.onFrame);
    }
  };

  Renderer.prototype.stop = function () {
    if (this.request !== 0) {
      cancelFrame(this.request);
      this.request = 0;
    }
  };

  /* In a worker this file only draws: the page sends the canvases, the preset and the geometry. */
  if (typeof document === 'undefined') {
    var renderer = null;
    root.onmessage = function (event) {
      var message = event.data;
      if (message.type === 'init') {
        renderer = new Renderer(message.sky, message.planet, message.preset, message.still, function (type) {
          root.postMessage({ type: type });
        });
        renderer.geometry = message.geometry;
        if (!renderer.begin()) {
          root.postMessage({ type: 'fail' });
        }
      } else if (renderer) {
        renderer.handle(message);
      }
    };
    root.postMessage({ type: 'hello' });
    return;
  }

  var workerUrl = '';

  /* The page side of one banner: it owns the two canvas elements and measures them. */
  function Banner(canvas, preset) {
    this.canvas = canvas;
    this.preset = preset;
    this.planetCanvas = this.addPlanetCanvas();
    this.worker = null;
    this.renderer = null;
    this.handedOver = false;
    this.visible = true;
    this.still = HONOR_REDUCED_MOTION && root.matchMedia &&
      root.matchMedia('(prefers-reduced-motion: reduce)').matches;
    if (preset.pixel) {
      canvas.style.imageRendering = 'pixelated';
    }

    var self = this;
    var box = canvas.parentNode;
    if (root.ResizeObserver) {
      new ResizeObserver(function () {
        self.layout();
      }).observe(box);
    } else {
      root.addEventListener('resize', function () {
        self.layout();
      });
    }
    if (root.IntersectionObserver) {
      new IntersectionObserver(function (entries) {
        self.visible = entries[entries.length - 1].isIntersecting;
        self.send({ type: 'run', on: self.visible });
      }).observe(box);
    }

    if (!this.startWorker()) {
      this.startLocal();
    }
  }

  Banner.prototype.addPlanetCanvas = function () {
    var planet = document.createElement('canvas');
    planet.setAttribute('aria-hidden', 'true');
    planet.style.cssText = 'position:absolute;display:none;opacity:0;transition:opacity 0.8s;pointer-events:none';
    if (this.preset.pixel) {
      planet.style.imageRendering = 'pixelated';
    }
    this.canvas.parentNode.insertBefore(planet, this.canvas.nextSibling);
    return planet;
  };

  Banner.prototype.startWorker = function () {
    var self = this;
    if (!root.Worker || !root.Blob || !root.URL || !this.canvas.transferControlToOffscreen) {
      return false;
    }
    try {
      if (!workerUrl) {
        workerUrl = URL.createObjectURL(new Blob(['(' + spaceBanner.toString() + ')(self);'],
          { type: 'text/javascript' }));
      }
      this.worker = new Worker(workerUrl);
    } catch (error) {
      this.worker = null;
      return false;
    }
    this.worker.onmessage = function (event) {
      self.onWorkerMessage(event.data);
    };
    this.worker.onerror = function (event) {
      event.preventDefault();
      self.leaveWorker();
    };
    return true;
  };

  Banner.prototype.onWorkerMessage = function (message) {
    var sky;
    var planet;
    if (message.type === 'hello') {
      sky = this.canvas.transferControlToOffscreen();
      planet = this.planetCanvas.transferControlToOffscreen();
      this.handedOver = true;
      this.placePlanetCanvas(this.geometry());
      this.worker.postMessage({
        type: 'init',
        sky: sky,
        planet: planet,
        preset: this.preset,
        still: this.still,
        geometry: this.geometry()
      }, [sky, planet]);
      this.worker.postMessage({ type: 'run', on: this.visible });
    } else if (message.type === 'fail') {
      this.leaveWorker();
    } else {
      this.onNotice(message.type);
    }
  };

  /* The worker could not draw: the page draws instead, on fresh canvases if the old ones were handed over. */
  Banner.prototype.leaveWorker = function () {
    var fresh;
    if (!this.worker) {
      return;
    }
    this.worker.terminate();
    this.worker = null;
    if (this.handedOver) {
      this.handedOver = false;
      fresh = this.canvas.cloneNode(false);
      fresh.removeAttribute('data-ready');
      this.canvas.parentNode.replaceChild(fresh, this.canvas);
      this.canvas = fresh;
      this.planetCanvas.parentNode.removeChild(this.planetCanvas);
      this.planetCanvas = this.addPlanetCanvas();
    }
    this.startLocal();
  };

  Banner.prototype.startLocal = function () {
    var self = this;
    this.renderer = new Renderer(this.canvas, this.planetCanvas, this.preset, this.still, function (type) {
      self.onNotice(type);
    });
    this.renderer.visible = this.visible;
    this.layout();
    if (!this.renderer.begin()) {
      this.renderer = null;
    }
  };

  Banner.prototype.onNotice = function (type) {
    if (type === 'sky') {
      this.canvas.setAttribute('data-ready', '');
    } else if (type === 'planet') {
      this.planetCanvas.style.opacity = '1';
    }
  };

  Banner.prototype.send = function (message) {
    if (this.worker) {
      if (this.handedOver) {
        this.worker.postMessage(message);
      }
    } else if (this.renderer) {
      this.renderer.handle(message);
    }
  };

  /* Measures the banner. Returns null while it has no size. */
  Banner.prototype.geometry = function () {
    var preset = this.preset;
    var width = this.canvas.clientWidth;
    var height = this.canvas.clientHeight;
    if (width === 0 || height === 0) {
      return null;
    }
    var placed = width < NARROW_WIDTH && preset.planetNarrow ? preset.planetNarrow : preset.planet;
    var circle = [placed[0] * width, placed[1] * height, placed[2] * height];
    var step = preset.pixel || 1;
    var margin = preset.haze[3] > 0 ? 14 : 2;
    return {
      width: width,
      height: height,
      ratio: preset.pixel ? 1 / preset.pixel : Math.min(root.devicePixelRatio || 1, MAX_PIXEL_RATIO),
      circle: circle,
      box: [
        Math.max(0, Math.floor((circle[0] - circle[2] - margin) / step) * step),
        Math.max(0, Math.floor((circle[1] - circle[2] - margin) / step) * step),
        Math.min(width, Math.ceil((circle[0] + circle[2] + margin) / step) * step),
        Math.min(height, Math.ceil((circle[1] + circle[2] + margin) / step) * step)
      ]
    };
  };

  /* Puts the planet canvas over the part of the banner that the planet covers. */
  Banner.prototype.placePlanetCanvas = function (geometry) {
    var style = this.planetCanvas.style;
    var box;
    if (!geometry || geometry.box[2] <= geometry.box[0] || geometry.box[3] <= geometry.box[1]) {
      style.display = 'none';
      return;
    }
    box = geometry.box;
    style.display = 'block';
    style.left = (this.canvas.offsetLeft + box[0]) + 'px';
    style.top = (this.canvas.offsetTop + box[1]) + 'px';
    style.width = (box[2] - box[0]) + 'px';
    style.height = (box[3] - box[1]) + 'px';
  };

  Banner.prototype.layout = function () {
    var geometry = this.geometry();
    this.placePlanetCanvas(geometry);
    if (geometry) {
      this.send({ type: 'layout', geometry: geometry });
    }
  };

  function startAll() {
    var list = document.querySelectorAll('canvas[data-space-banner]');
    var index;
    var preset;
    for (index = 0; index < list.length; index++) {
      preset = PRESETS[list[index].getAttribute('data-space-banner')];
      if (preset) {
        new Banner(list[index], preset);
      }
    }
  }

  /* The page is painted once before the banners start. */
  function startAfterPaint() {
    root.requestAnimationFrame(function () {
      root.setTimeout(startAll, 0);
    });
  }

  if (document.readyState === 'loading') {
    document.addEventListener('DOMContentLoaded', startAfterPaint);
  } else {
    startAfterPaint();
  }
})(self);
