import * as THREE from "three";

/**
 * Applies a translucent holographic projection shader patch to a cloned Operative FigureInstance's
 * own per-instance materials, without modifying `figures.ts` or `figureShader.ts`.
 * - `clone`: solid fighting hologram double (team-tinted Fresnel rim, high opacity, rising pulse)
 * - `decoy`: unmistakable broadcast phantom (animated horizontal scanlines, glowing Fresnel contour)
 */
export function applyHologramEffect(
  root: THREE.Object3D,
  mode: "clone" | "decoy",
  teamHex: number,
  clock: { value: number },
): void {
  const isDecoy = mode === "decoy";
  const holoColor = new THREE.Color(teamHex);
  const rimTint = holoColor.clone().lerp(new THREE.Color(0x88f4ff), isDecoy ? 0.35 : 0.22);

  root.traverse((obj) => {
    const mesh = obj as THREE.Mesh;
    if (!mesh.isMesh) return;
    const mats = Array.isArray(mesh.material) ? mesh.material : [mesh.material];
    for (const mat of mats) {
      if (!(mat instanceof THREE.ShaderMaterial)) continue;
      if (mat.uniforms.teamColor && mat.fragmentShader.includes("#include <colorspace_fragment>") && !mat.uniforms.holoClock) {
        mat.uniforms.holoClock = clock;
        mat.uniforms.holoMode = { value: isDecoy ? 1.0 : 0.0 };
        mat.uniforms.holoTint = { value: rimTint };
        mat.transparent = true;
        mat.depthWrite = !isDecoy;
        mat.fragmentShader =
          "uniform float holoClock;\nuniform float holoMode;\nuniform vec3 holoTint;\n" +
          mat.fragmentShader.replace(
            "#include <colorspace_fragment>",
            /* glsl */ `
            {
              vec3 _hCol = gl_FragColor.rgb;
              float _hFres = pow(max(1.0 - max(dot(nSurf, viewDir), 0.0), 1e-4), 2.1);
              float _hScan = smoothstep(0.62, 0.92, fract(vLocalPos.y * 13.0 - holoClock * 2.4));
              float _hWave = smoothstep(0.82, 0.96, fract(vLocalPos.y * 1.4 - holoClock * 0.65));
              if (holoMode > 0.5) {
                // Decoy: distinct broadcast phantom with crisp silhouette, scrolling scanlines, and luminous contour rim.
                vec3 _phantom = mix(_hCol * 0.86, holoTint * 1.15, 0.20 + 0.44 * _hFres + 0.30 * _hScan);
                _phantom += holoTint * (0.48 * _hFres + 0.30 * _hScan);
                float _flicker = 0.94 + 0.06 * sin(holoClock * 17.0 + vLocalPos.y * 9.0);
                float _alpha = clamp(mix(0.56, 0.92, _hFres) * (0.86 + 0.14 * _hScan) * _flicker, 0.44, 0.95);
                gl_FragColor = vec4(_phantom, _alpha);
              } else {
                // Clone: solid translucent holographic double keeping clear operative silhouette.
                vec3 _double = mix(_hCol, holoTint * 1.15, 0.16 + 0.38 * _hFres + 0.12 * _hWave);
                _double += holoTint * (0.34 * _hFres + 0.14 * _hWave);
                float _alpha = clamp(mix(0.80, 0.97, _hFres), 0.78, 0.98);
                gl_FragColor = vec4(_double, _alpha);
              }
            }
            #include <colorspace_fragment>`,
          );
        mat.needsUpdate = true;
      } else if (mat.side === THREE.BackSide && mat.uniforms.inkColor) {
        // Clone/decoy outline shifts to a luminous team holo contour instead of heavy black ink.
        mat.uniforms.inkColor = { value: holoColor.clone().multiplyScalar(isDecoy ? 0.95 : 0.55) };
        mat.transparent = true;
        if (!mat.fragmentShader.includes("holoOutline")) {
          mat.fragmentShader = mat.fragmentShader.replace(
            "gl_FragColor = vec4(",
            `/* holoOutline */ gl_FragColor = vec4(`,
          ).replace(
            ", 1.0);",
            `, ${isDecoy ? "0.72" : "0.86"});`,
          );
          mat.needsUpdate = true;
        }
      }
    }
  });
}
