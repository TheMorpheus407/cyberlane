// Spring bones for ponytails, stoles, tails and hanging parts of the Operative figures, taken over from
// the figures' proof scene (same rule: VRM-style verlet tails, pulled towards the animated pose, with
// gravity, a swing limit, colliders and the floor). Changed for the game: temporaries are reused instead of
// allocated per step, because ten figures step this every frame.
import * as THREE from "three";

export interface SpringParams {
  stiffness: number;
  drag: number;
  gravity: number;
  radius: number;
  maxAngle?: number;
  /** Optional per-joint bend angle limit (radians) between consecutive segments to prevent sharp kinks. */
  maxJointBend?: number;
  keyedStiffness?: number;
  followAnimatedPath?: boolean;
}
export interface Collider {
  bone: THREE.Object3D;
  offset: THREE.Vector3;
  radius: number;
}

interface Joint {
  bone: THREE.Object3D;
  restQuat: THREE.Quaternion;
  animQuat: THREE.Quaternion;
  restDir: THREE.Vector3;
  length: number;
  tail: THREE.Vector3;
  prev: THREE.Vector3;
}

const _v = new THREE.Vector3();
const _w = new THREE.Vector3();
const _q = new THREE.Quaternion();
const _pq = new THREE.Quaternion();
const _head = new THREE.Vector3();
const _next = new THREE.Vector3();
const _restW = new THREE.Vector3();
const _cur = new THREE.Vector3();
const _axis = new THREE.Vector3();
const _off = new THREE.Vector3();
const _want = new THREE.Vector3();
const _rip = new THREE.Vector3();
const _delta = new THREE.Quaternion();
const _scale = new THREE.Vector3();
const _mid = new THREE.Vector3();
const _prevDir = new THREE.Vector3();
const _matPos = new THREE.Vector3();
const _centres: THREE.Vector3[] = [];
const SEGMENT_CHECKS = [0.35, 0.70];

function pushOutOfColliders(
  head: THREE.Vector3,
  tip: THREE.Vector3,
  length: number,
  radius: number,
  colliders: Collider[],
): boolean {
  // Nothing moves a collider while one segment is pushed out: its world place is taken once, not in every pass.
  for (let i = 0; i < colliders.length; i++) {
    const c = colliders[i];
    const centre = (_centres[i] ??= new THREE.Vector3());
    c.bone.updateWorldMatrix(true, false);
    centre.setFromMatrixPosition(c.bone.matrixWorld);
    c.bone.matrixWorld.decompose(_matPos, _pq, _scale);
    centre.add(_off.copy(c.offset).applyQuaternion(_pq));
  }
  let pushed = false;
  for (let pass = 0; pass < 3; pass++) {
    for (let i = 0; i < colliders.length; i++) {
      const centre = _centres[i];
      const r = colliders[i].radius + radius;
      // Check two interior points along the segment plus the tip so nothing slices through head/ears/wrists.
      for (const frac of SEGMENT_CHECKS) {
        _mid.lerpVectors(head, tip, frac);
        if (_mid.distanceTo(centre) < r) {
          _mid.sub(centre).setLength(r).add(centre);
          tip.copy(_mid).sub(head).setLength(length).add(head);
          pushed = true;
        }
      }
      if (tip.distanceTo(centre) < r) {
        tip.sub(centre).setLength(r).add(centre);
        tip.sub(head).setLength(length).add(head);
        pushed = true;
      }
    }
    if (tip.y < radius) {
      tip.y = radius;
      tip.sub(head).setLength(length).add(head);
      pushed = true;
    }
  }
  return pushed;
}

export class SpringChain {
  readonly joints: Joint[] = [];
  private readonly p: SpringParams;
  private readonly colliders: Collider[];

  /** `bones`: the chain in order; the last one is the end bone that only marks the tail. */
  constructor(bones: THREE.Object3D[], p: SpringParams, colliders: Collider[]) {
    this.p = p;
    this.colliders = colliders;
    for (let i = 0; i < bones.length - 1; i++) {
      const b = bones[i];
      const d = bones[i + 1].position.clone();
      this.joints.push({
        bone: b,
        restQuat: b.quaternion.clone(),
        animQuat: b.quaternion.clone(),
        restDir: d.clone().normalize(),
        length: d.length(),
        tail: new THREE.Vector3(),
        prev: new THREE.Vector3(),
      });
    }
  }

  private restWorldQuat(j: Joint, out: THREE.Quaternion): THREE.Quaternion {
    (j.bone.parent as THREE.Object3D).getWorldQuaternion(out);
    return out.multiply(j.animQuat);
  }

  /** Before the mixer: back to rest, so that a clip that keys a chain bone overwrites it and others leave rest. */
  beforeMixer(): void {
    for (const j of this.joints) j.bone.quaternion.copy(this.p.followAnimatedPath ? j.animQuat : j.restQuat);
  }

  /** After the mixer: the local rotation of this frame is the target the spring pulls towards. */
  afterMixer(): void {
    for (const j of this.joints) j.animQuat.copy(j.bone.quaternion);
  }

  reset(): void {
    for (const j of this.joints) {
      j.bone.quaternion.copy(j.animQuat);
      j.bone.updateMatrixWorld(true);
      j.bone.getWorldPosition(_head);
      this.restWorldQuat(j, _q);
      _v.copy(j.restDir).applyQuaternion(_q).multiplyScalar(j.length * this.worldScale(j)).add(_head);
      j.tail.copy(_v);
      j.prev.copy(_v);
    }
  }

  private worldScale(j: Joint): number {
    return (j.bone.parent as THREE.Object3D).getWorldScale(_scale).x;
  }

  step(dt: number): void {
    const kRest = Math.min(1, this.p.stiffness * dt * 60);
    const kKeyed = Math.min(1, (this.p.keyedStiffness ?? 0.8) * dt * 60);
    const maxA = this.p.maxAngle ?? 1.0;
    const maxBend = this.p.maxJointBend ?? 0;
    let hasPrevDir = false;
    for (let ji = 0; ji < this.joints.length; ji++) {
      const j = this.joints[ji];
      const k = this.p.followAnimatedPath ? 1 : Math.abs(j.animQuat.dot(j.restQuat)) < 0.99995 ? kKeyed : kRest;
      j.bone.quaternion.copy(j.animQuat);
      j.bone.updateMatrixWorld(true);
      j.bone.getWorldPosition(_head);
      this.restWorldQuat(j, _q);
      const L = j.length * this.worldScale(j);
      const target = _v.copy(j.restDir).applyQuaternion(_q).multiplyScalar(L).add(_head);
      if (k >= 0.99) {
        // Enforce body/head/ear/arm/skirt collider push-out and per-joint curvature limit on keyed paths.
        const nextK = _next.copy(target);
        let modified = pushOutOfColliders(_head, nextK, L, this.p.radius, this.colliders);
        if (maxBend > 0 && hasPrevDir) {
          _cur.copy(nextK).sub(_head).normalize();
          const bend = _prevDir.angleTo(_cur);
          if (bend > maxBend) {
            _axis.crossVectors(_prevDir, _cur);
            if (_axis.lengthSq() > 1e-8) {
              _axis.normalize();
              nextK.copy(_prevDir).applyAxisAngle(_axis, maxBend).multiplyScalar(L).add(_head);
              pushOutOfColliders(_head, nextK, L, this.p.radius, this.colliders);
              modified = true;
            }
          }
        }
        j.prev.copy(j.tail);
        j.tail.copy(nextK);
        if (modified) {
          const want = _want.copy(nextK).sub(_head).normalize();
          (j.bone.parent as THREE.Object3D).getWorldQuaternion(_pq);
          const local = want.applyQuaternion(_pq.invert()).normalize();
          const restInParent = _rip.copy(j.restDir).applyQuaternion(j.animQuat);
          _delta.setFromUnitVectors(restInParent, local);
          j.bone.quaternion.copy(_delta.multiply(j.animQuat));
        } else {
          j.bone.quaternion.copy(j.animQuat);
        }
        j.bone.updateMatrixWorld(true);
        _prevDir.copy(nextK).sub(_head).normalize();
        hasPrevDir = true;
        continue;
      }
      const vel = _w.subVectors(j.tail, j.prev).multiplyScalar(1 - this.p.drag);
      const next = _next.copy(j.tail).add(vel);
      next.lerp(target, k);
      next.y -= this.p.gravity * 9.81 * dt * dt;
      next.sub(_head).setLength(L).add(_head);
      const restW = _restW.copy(target).sub(_head).normalize();
      const cur = _cur.copy(next).sub(_head).normalize();
      const a = restW.angleTo(cur);
      if (a > maxA) {
        _axis.crossVectors(restW, cur).normalize();
        next.copy(restW.applyAxisAngle(_axis, maxA).multiplyScalar(L).add(_head));
      }
      pushOutOfColliders(_head, next, L, this.p.radius, this.colliders);
      j.prev.copy(j.tail);
      j.tail.copy(next);
      const want = _want.copy(next).sub(_head).normalize();
      (j.bone.parent as THREE.Object3D).getWorldQuaternion(_pq);
      const local = want.applyQuaternion(_pq.invert()).normalize();
      const restInParent = _rip.copy(j.restDir).applyQuaternion(j.animQuat);
      _delta.setFromUnitVectors(restInParent, local);
      j.bone.quaternion.copy(_delta.multiply(j.animQuat));
      j.bone.updateMatrixWorld(true);
      _prevDir.copy(next).sub(_head).normalize();
      hasPrevDir = true;
    }
  }
}
