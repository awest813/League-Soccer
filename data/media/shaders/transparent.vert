#version 150

/* Forward-blended transparent pass. Mirrors simple.vert (same attribute layout,
   so it reuses the vertex buffers built for the deferred 'simple' shader) but
   only outputs what the transparent fragment shader needs. */

#pragma optimize(on)

uniform mat4 modelMatrix;
uniform mat4 viewMatrix;
uniform mat4 projectionMatrix;

in vec4 position;
in vec3 normal;
in vec3 texcoord;

// view space
out vec4 frag_position;
out vec3 frag_normal;
out vec3 frag_texcoord;

void main(void) {
  mat4 modelViewMatrix = viewMatrix * modelMatrix;
  frag_position = modelViewMatrix * position;

  mat3 normalMatrix = transpose(inverse(mat3(modelMatrix)));
  frag_normal = normalMatrix * normal;
  frag_texcoord.st = texcoord.st;

  gl_Position = projectionMatrix * frag_position;
}
