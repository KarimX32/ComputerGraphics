// BoomGL engine — a small WebGL2 (OpenGL ES 3.0) 3D engine written for this game.
// No third-party graphics library: math, scene graph, mesh generation, GLSL shaders,
// lighting, shadow mapping, render targets and the draw loop all live in this folder.
//
//   math.js        vectors, matrices, quaternions, colours, bounds, frustum
//   core.js        Object3D tree, buffers, cameras, lights, textures, render targets
//   geometries.js  procedural meshes (box, sphere, cylinder, torus, extrusion, ...)
//   materials.js   material parameter sets
//   glsl.js        shader sources (PBR lighting, unlit, points, lines, depth)
//   renderer.js    the WebGL2 renderer
export * from './constants.js';
export * from './math.js';
export * from './core.js';
export * from './geometries.js';
export * from './materials.js';
export { WebGLRenderer } from './renderer.js';
