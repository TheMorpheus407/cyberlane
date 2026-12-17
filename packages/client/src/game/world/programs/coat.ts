import * as THREE from "three";
import { TEAM_COLOR } from "../../colors.ts";
import type { FieldObject } from "./objects.ts";

export function fieldCoat(kind: FieldObject, team: keyof typeof TEAM_COLOR, clock: { value: number }, sheet?: THREE.Texture, painted = false): THREE.ShaderMaterial {
  const smoke = kind === "smoke";
  return new THREE.ShaderMaterial({
    defines: { [kind.toUpperCase()]: 1, ...(painted ? { PAINTED: 1 } : {}) }, transparent: smoke, depthWrite: !smoke,
    uniforms: { tint: { value: new THREE.Color(TEAM_COLOR[team]) }, seconds: clock, sheet: { value: sheet ?? null } },
    vertexShader: `
      attribute vec4 color;
      uniform float seconds;
      varying vec4 enamel;
      varying vec2 tex;
      varying vec3 surface, local, facing;
      varying float grazing;
      void main() {
        vec3 p = position;
        enamel = color;
        tex = uv;
        #ifdef DECOY
          p.y += 0.025*sin(seconds*3.8);
        #endif
        #ifdef PICKUP
          if (p.y>0.30) p.y += 0.065*sin(seconds*2.6);
        #endif
        #ifdef BRUSH
          p.x += p.y*p.y*0.055*sin(seconds*2.0+p.z*5.0);
        #endif
        #ifdef SMOKE
          p.x += 0.052*p.y*sin(seconds*1.6+p.z*3.0);
          p.y *= 0.94+0.08*sin(seconds*1.4+p.x*4.0);
        #endif
        local = p;
        #ifdef USE_INSTANCING
          mat4 pose = modelMatrix*instanceMatrix;
        #else
          mat4 pose = modelMatrix;
        #endif
        facing = normal;
        surface = normalize(mat3(pose)*normal);
        grazing = abs(dot(surface,normalize(cameraPosition-(pose*vec4(p,1.0)).xyz)));
        gl_Position = projectionMatrix*viewMatrix*pose*vec4(p,1.0);
      }`,
    fragmentShader: `
      uniform sampler2D sheet;
      uniform vec3 tint;
      uniform float seconds;
      varying vec4 enamel;
      varying vec2 tex;
      varying vec3 surface, local, facing;
      varying float grazing;
      void main() {
        float sun = dot(normalize(surface), normalize(vec3(-0.45,0.87,0.32)));
        vec3 paint = enamel.rgb * mix(vec3(0.36,0.41,0.52),vec3(0.94,0.94,0.90),smoothstep(0.16,0.24,sun));
        float pulse = 0.97+0.055*sin(seconds*2.4+local.y*2.0);
        vec3 lit = mix(tint,vec3(1.0),0.12)*pulse;
        vec3 c = mix(lit,paint,enamel.a);
        #if !defined(PAINTED) && !defined(SMOKE) && !defined(BRUSH)
          vec3 n = abs(facing);
          vec2 metres = n.y>max(n.x,n.z) ? local.xz : n.x>n.z ? local.zy : local.xy;
          vec3 stock = texture2D(sheet,metres*1.22+0.45).rgb;
          float armour = smoothstep(0.09,0.5,enamel.r)*enamel.a;
          c = mix(c,c*(0.20+1.36*stock),armour);
        #endif
        float alpha = 1.0;
        #ifdef PAINTED
          vec3 skin = texture2D(sheet,tex).rgb;
          float glass = smoothstep(0.033,0.19,min(skin.g,skin.b)-skin.r*1.32);
          float backlight = 1.0-smoothstep(0.04,0.37,grazing);
          c = mix(skin*(0.71+0.55*smoothstep(0.02,0.22,sun)),lit,glass);
          #ifdef CLONE
            c += lit*(0.10*backlight + 0.44*(1.0-smoothstep(0.012,0.033,abs(local.y-1.35))));
          #endif
        #endif
        #ifdef PORTAL
          if(enamel.a>0.45 && enamel.a<0.65) {
            float radius = length(local.xz);
            float spiral = 0.5+0.5*cos(radius*24.0-atan(local.z,local.x)*2.0-seconds*2.3);
            c = vec3(0.014,0.027,0.055)+tint*(0.035+0.32*pow(spiral,6.0)*radius);
          }
        #endif
        #ifdef BRUSH
          if(enamel.a>0.5) {
            vec4 blade = texture2D(sheet,tex);
            if(blade.a<0.41) discard;
            c = blade.rgb*vec3(0.91,1.34,1.20)+vec3(0.008,0.020,0.018);
          }
        #endif
        #ifdef DECOY
          c = (c*0.73+tint*(0.06+0.39*(1.0-smoothstep(0.12,0.42,grazing))))*(0.71+0.29*smoothstep(0.10,0.5,fract(local.y*13.0-seconds*0.7)));
        #endif
        #ifdef SMOKE
          vec3 vapour = texture2D(sheet,tex).rgb;
          float density = max(vapour.r,max(vapour.g,vapour.b));
          alpha = smoothstep(0.004,0.22,density)*0.65;
          c = vec3(0.075,0.099,0.14)+vapour*vec3(0.61,0.68,0.78);
          if (alpha<0.012) discard;
        #endif
        #if !defined(SMOKE) && !defined(BRUSH)
          c *= mix(0.45,1.0,smoothstep(0.025,0.11,grazing));
        #endif
        gl_FragColor=vec4(c,alpha);
        #include <colorspace_fragment>
      }`,
  });
}
