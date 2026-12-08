#version 150

#pragma optimize(on)

/* Forward alpha-blended pass for geometry whose scene opacity is below 1
   (currently the human-controlled player followed by the Player camera). This
   object is excluded from the deferred G-buffer pass, so it is composited here
   over the finished background image using standard alpha blending. */

uniform sampler2D map_albedo;  // 0
uniform sampler2D map_depth;   // 3 (opaque scene depth, for occlusion)

uniform float objectOpacity;

// The view rectangle, used to map gl_FragCoord into the depth texture's UV space.
uniform float contextWidth;
uniform float contextHeight;
uniform float contextX;
uniform float contextY;

in vec3 frag_normal;
in vec3 frag_texcoord;

out vec4 stdout;

void main(void) {
  vec4 base = texture2D(map_albedo, frag_texcoord.st);
  if (base.a < 0.12) discard;

  // Occlusion against the opaque depth buffer. The transparent object is not in
  // the depth buffer (it is left out of the deferred pass), so compare its own
  // NDC depth to the stored opaque depth at this pixel. Both use the same
  // projection matrix, so the raw [0,1] depths compare directly: a fragment
  // behind opaque geometry (goalposts, other players) is discarded, while a
  // fragment over the farther background composites normally.
  vec2 texCoord = gl_FragCoord.xy;
  texCoord.x -= contextX;
  texCoord.y -= contextY;
  texCoord.x /= contextWidth;
  texCoord.y /= contextHeight;
  float opaqueDepth = texture2D(map_depth, texCoord).x;
  if (gl_FragCoord.z > opaqueDepth + 0.0005) discard;

  // Lightweight forward shading (single view-space key light + ambient term)
  // approximates the deferred lighting for this fading object. Only the
  // translucent followed player uses this path; the default opaque path uses
  // the full deferred lighting pipeline.
  vec3 n = normalize(frag_normal);
  vec3 lightDir = normalize(vec3(0.2, 0.6, 0.7));
  float ndl = max(dot(n, lightDir), 0.0);
  vec3 color = base.rgb * (0.55 + 0.5 * ndl);

  stdout = vec4(color, objectOpacity);
}
