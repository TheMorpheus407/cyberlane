/* Hash of the world state. Covers everything that influences the future of the match; derived data (spatial
 * index, search buffers) and the event lists of the window are left
 * out. */
#include "sim/systems/hashState.h"

#include "sim/math/hash.h"
#include "sim/programs/blocking.h"
#include "sim/programs/types.h"
#include "sim/programs/uptime.h"
#include "sim/systems/commands.h"
#include "sim/systems/transaction.h"
#include "sim/types.h"

namespace cl::sim {

std::string hashWorld(base::Ref<World> world) {
  const auto h = createHasher();
  h->int_(world->tick);
  h->int_(world->seed);
  h->int_(world->nextId);
  h->int_(world->winner);
  h->int_(world->endTick);
  h->int_(world->entities.length());
  for (const auto& e : world->entities) {
    h->int_(e->id);
    h->str(base::str(e->kind));
    h->str(e->subtype);
    h->int_(e->team);
    h->num(e->x);
    h->num(e->y);
    h->num(e->prevX);
    h->num(e->prevY);
    h->num(e->facingX);
    h->num(e->facingY);
    h->num(e->radius);
    h->bool_(e->alive);
    h->bool_(e->removed);
    h->bool_(e->inert);
    h->bool_(e->detects);
    h->int_(e->alias[0]);
    h->int_(e->alias[1]);
    h->int_(e->seenBy);
    h->int_(e->coverId);
    h->num(e->hp);
    h->num(e->maxHp);
    h->num(e->plating);
    h->num(e->firewall);
    h->bool_(e->vulnerable);
    h->num(e->speed);
    h->num(e->baseSpeed);
    h->num(e->baseAtkDamage);
    h->num(e->baseAps);
    h->num(e->basePlating);
    h->num(e->baseFirewall);
    h->num(e->baseRegen);
    h->num(e->baseCompute);
    h->str(base::str(e->atkType));
    h->int_(e->path.length());
    for (double i = e->pathIdx; i < e->path.length(); i++) h->num(e->path[i]);
    h->int_(e->pathIdx);
    h->num(e->goalX);
    h->num(e->goalY);
    h->int_(e->stuck);
    h->num(e->atkDamage);
    h->int_(e->atkCooldown);
    h->int_(e->atkReadyTick);
    h->int_(e->swingTarget);
    h->int_(e->targetId);
    h->int_(e->thinkTick);
    h->int_(e->order);
    h->bool_(e->allowOwn);
    h->bool_(e->keepAttacking);
    h->int_(e->respawnTick);
    h->int_(e->chaseTick);
    h->num(e->chaseX);
    h->num(e->chaseY);
    h->int_(e->lane);
    h->int_(e->routeIdx);
    h->bool_(e->prefersStructures);
    h->int_(e->reward);
    h->int_(e->restoreTick);
    h->int_(e->aggroId);
    h->int_(e->aggroUntil);
    h->int_(e->campId);
    h->num(e->homeX);
    h->num(e->homeY);
    h->int_(e->srcId);
    h->int_(e->expireTick);
    h->int_(e->aliveSince);
    if (e->kind == EntityKind::pickup) {
      h->int_(e->buffUntil);
      h->int_(e->originTeam);
    }
    if (e->payload) {
      h->num(e->payload->amount);
      h->int_(e->payload->attackerId);
      h->int_(e->payload->attackerSeat);
      h->int_(e->payload->critical.orElse(false) ? 1 : 0);
      h->int_(e->payload->riders ? e->payload->riders->length() : 0);
    }
    // Programs (M3). Units without anything going on are the common case and cost four words.
    h->int_(e->statusCount);
    h->int_(e->cc);
    h->int_(e->dispTicks);
    h->int_(e->busyUntil);
    if (e->kind == EntityKind::operative) {
      h->bool_(e->amActive);
      h->int_(e->orderSeq);
      h->int_(e->castSeq);
      if (e->amActive) {
        h->num(e->amX);
        h->num(e->amY);
      }
      h->bool_(e->hold);
      h->bool_(e->selfTarget);
      h->bool_(e->guardPlaced);
      if (e->guardPlaced) {
        h->num(e->guardX);
        h->num(e->guardY);
      }
      h->int_(e->guardTick);
      h->num(e->bw);
      h->num(e->en);
      h->num(e->bwMax);
      h->num(e->enMax);
      h->num(e->bwRegen);
      h->num(e->enRegen);
      h->num(e->compute);
      h->num(e->regen);
      h->num(e->atkRange);
      h->num(e->projSpeed);
      h->num(e->vision);
      h->num(e->resilience);
      h->num(e->baseLifesteal);
      h->num(e->critChance);
      h->num(e->critAcc);
      h->num(e->kineticPen);
      h->num(e->techPen);
      h->num(e->healPower);
      h->num(e->baseRechargeHaste);
      h->int_(e->hurtTick);
      h->int_(e->stillSince);
      h->int_(e->sortieUntil);
      h->int_(e->history.length());
      for (double i = 0; i < e->history.length(); i++) h->num(e->history[i]);
      h->int_(e->coverSince);
    }
    if (e->dispTicks > 0) {
      h->num(e->dispVX);
      h->num(e->dispVY);
      h->int_(e->dispKind);
    }
    h->bool_(e->isSummon);
    h->int_(e->stealth);
    h->num(e->stealthRadius);
    h->num(e->trueSight);
    h->str(e->disguise);
    h->int_(e->disguiseAlias[0]);
    h->int_(e->disguiseAlias[1]);
    h->bool_(e->terrainPass);
    h->int_(e->revealed);
    h->int_(e->exposedUntil);
    h->num(e->shield);
    h->int_(e->prot);
    h->num(e->dmgRedPct);
    h->num(e->dmgRedFlat);
    h->num(e->hpFloor);
    h->num(e->healCut);
    h->num(e->resBoost);
    h->num(e->rechargeBoost);
    h->num(e->lifestealAtk);
    h->num(e->lifestealProg);
    h->num(e->lifestealDaemon);
    h->num(e->lifestealDot);
    for (double bi = 0; bi < UPTIME_BUCKETS().length(); bi++) {
      const auto ivs = e->uptime.get(UPTIME_BUCKETS()[bi]);
      h->int_(ivs ? ivs->length() : 0);
      if (ivs)
        for (double ui = 0; ui < ivs->length(); ui++) h->int_((*ivs)[ui]);
    }
    const auto o = e->obj;
    if (o.has()) {
      h->str(base::str(CL_GET(*o, type)));
      h->int_(CL_GET(*o, exec)->id);
      h->int_(CL_GET(*o, node));
      if (const auto oShot = o->tryAs<ShotObject>()) {
        h->num(oShot->vx);
        h->num(oShot->vy);
        h->num(oShot->speed);
        h->num(oShot->left);
        h->num(oShot->travelled);
        h->int_(oShot->hitsLeft);
        h->int_(oShot->hits.length());
        for (double hi = 0; hi < oShot->hits.length(); hi++) h->int_(oShot->hits[hi]);
        h->num(oShot->falloff);
        h->bool_(oShot->returns);
        h->int_(oShot->backHits);
        h->num(oShot->backMul);
        h->num(oShot->c->mul);
        h->num(oShot->c->dist);
        h->int_(oShot->c->stacks);
        h->bool_(oShot->returning);
        h->bool_(oShot->bouncesLeft.has());
        h->int_(oShot->bouncesLeft.orElse(-1));
        h->num(oShot->bounceRange.orElse(-1));
        h->bool_(oShot->stickDelay.has());
        h->num(oShot->stickDelay.orElse(-1));
        h->int_(oShot->stickNode.orElse(-1));
        h->bool_(oShot->grapple.orElse(false));
        h->bool_(oShot->grappleTerrain.orElse(false));
        h->num(oShot->grapplePullSpeed.orElse(0));
      } else if (const auto oHoming = o->tryAs<HomingObject>()) {
        h->int_(oHoming->until);
        h->num(oHoming->c->mul);
        h->num(oHoming->c->dist);
        h->int_(oHoming->c->stacks);
      } else if (const auto oZone = o->tryAs<ZoneObject>()) {
        h->str(base::str(oZone->mode));
        h->int_(oZone->until);
        h->int_(oZone->next);
        h->int_(oZone->interval);
        h->int_(oZone->followId);
        h->num(oZone->revealRange);
        h->bool_(oZone->hp.has());
        h->num(oZone->hp.orElse(-1));
        h->bool_(oZone->destX.has());
        h->num(oZone->destX.orElse(0));
        h->bool_(oZone->destY.has());
        h->num(oZone->destY.orElse(0));
        h->bool_(oZone->bothTeams.orElse(false));
        h->str(oZone->pickupWho.has() ? base::str(*oZone->pickupWho) : "");
        h->str(oZone->stopsMove.has() ? base::str(*oZone->stopsMove) : "");
        h->str(oZone->stopsShots.has() ? base::str(*oZone->stopsShots) : "");
        h->int_(oZone->blocked ? oZone->blocked->length() : 0);
        if (oZone->blocked)
          for (double bi = 0; bi < oZone->blocked->length(); bi++) h->int_((*oZone->blocked)[bi]);
      } else if (const auto oSensor = o->tryAs<SensorObject>()) {
        h->num(oSensor->phase);
        h->num(oSensor->distance);
        h->num(oSensor->turn);
        h->num(oSensor->speed);
      } else if (const auto oSummon = o->tryAs<SummonObject>()) {
        h->str(base::str(oSummon->role));
        h->int_(oSummon->until);
        h->num(oSummon->damageTakenMul.orElse(1));
        h->bool_(oSummon->illusion.has());
        if (oSummon->illusion.has()) {
          h->int_(oSummon->illusion->seat);
          h->num(oSummon->illusion->maxHp);
          h->num(oSummon->illusion->hpFrac);
          h->num(oSummon->illusion->radius);
          h->int_(oSummon->illusion->buffs.length());
          for (double bi = 0; bi < oSummon->illusion->buffs.length(); bi++) {
            h->str(oSummon->illusion->buffs[bi]->name);
            h->int_(oSummon->illusion->buffs[bi]->until);
          }
        }
      } else if (const auto oWard = o->tryAs<WardObject>()) {
        h->int_(oWard->until);
      }
    }
  }
  h->int_(world->nextExecId);
  h->int_(world->nextStatusId);
  h->int_(world->statuses.length());
  for (const auto& s : world->statuses) {
    h->int_(s->id);
    h->int_(s->targetId);
    h->int_(s->exec->id);
    h->int_(s->node);
    h->str(base::str(s->kind));
    h->str(s->stat);
    h->str(s->key);
    h->num(s->value);
    h->int_(s->until);
    h->int_(s->next);
    h->int_(s->interval);
    h->num(s->dist);
    h->int_(s->stacks);
    h->num(s->mul);
    h->bool_(s->anchorId.has());
    h->int_(s->anchorId.orElse(-1));
    h->bool_(s->ax.has());
    h->num(s->ax.orElse(0));
    h->bool_(s->ay.has());
    h->num(s->ay.orElse(0));
  }
  for (const auto& list : base::Array<base::Array<base::Ref<FxEvent>>>{world->fxQueue, world->fxDelayed}) {
    h->int_(list.length());
    for (const auto& ev : list) {
      h->int_(ev->due);
      h->int_(ev->seq);
      h->int_(ev->exec->id);
      h->int_(ev->node);
      h->int_(ev->c->targetId);
      h->num(ev->c->x);
      h->num(ev->c->y);
      h->num(ev->c->ax);
      h->num(ev->c->ay);
      h->num(ev->c->dx);
      h->num(ev->c->dy);
      h->int_(ev->c->aimId);
      h->num(ev->c->dist);
      h->int_(ev->c->stacks);
      h->num(ev->c->mul);
      h->bool_(ev->c->self);
      h->bool_(ev->c->hold);
    }
  }
  for (const auto& p : world->players) {
    h->int_(p->seat);
    h->int_(p->credits);
    h->int_(p->earned);
    h->int_(p->spent);
    h->int_(p->kills);
    h->int_(p->deaths);
    h->int_(p->assists);
    h->int_(p->lastHits);
    h->int_(p->denies);
    h->int_(p->campKills);
    h->int_(p->nextSeq);
    for (const auto& id : p->build->augments.keys().sort()) {
      h->str(id);
      h->int_(p->build->augments[id]);
    }
    for (const auto& t : p->damagedAt) h->int_(t);
    h->int_(p->revision);
    h->int_(p->programs.length());
    for (const auto& ps : p->programs) {
      h->int_(ps->prog->keyHash);
      h->int_(ps->charges);
      h->num(ps->fill);
      h->int_(ps->stage);
      h->int_(ps->recastUntil);
      h->int_(ps->live == base::none ? 0 : ps->live->id);
      h->num(ps->procAcc);
      h->int_(ps->nth);
      h->int_(ps->nextPeriodic);
    }
    h->int_(p->price);
    h->bool_(p->casting.has());
    if (p->casting.has()) {
      h->int_(p->casting->ps->prog->keyHash);
      h->int_(p->casting->stage);
      h->int_(p->casting->endTick);
      h->num(p->casting->c->ax);
      h->num(p->casting->c->ay);
      h->int_(p->casting->c->aimId);
    }
    h->bool_(p->channel.has());
    if (p->channel.has()) {
      h->int_(p->channel->ps->prog->keyHash);
      h->int_(p->channel->exec->id);
      h->int_(p->channel->startTick);
      h->int_(p->channel->nextTick);
      h->int_(p->channel->endTick);
    }
    h->int_(p->rosterAlias[0]);
    h->int_(p->rosterAlias[1]);
    h->int_(p->dmgRchHist.length());
    for (double di = 0; di < p->dmgRchHist.length(); di++) h->num(p->dmgRchHist[di]);
    h->int_(p->usedLocks.length());
    for (const auto& lock : p->usedLocks) {
      h->int_(lock->prog->keyHash);
      h->int_(lock->until);
      const auto keys = lock->augments.keys().sort();
      h->int_(keys.length());
      for (double ki = 0; ki < keys.length(); ki++) {
        h->str(keys[ki]);
        h->int_(lock->augments.get(keys[ki]).orElse(0));
      }
    }
    for (double t = 0; t < 2; t++) {
      const auto seen = p->lastSeenCast[t];
      h->bool_(seen.has());
      if (seen.has()) h->int_(seen->keyHash);
    }
    h->bool_(p->copy.has());
    if (p->copy.has()) {
      h->int_(p->copy->source->keyHash);
      h->int_(p->copy->rawProg->keyHash);
      h->num(p->copy->budget);
      const auto cps = p->copy->state;
      h->int_(cps->prog->keyHash);
      h->int_(cps->charges);
      h->num(cps->fill);
      h->int_(cps->stage);
      h->int_(cps->recastUntil);
      h->int_(cps->live == base::none ? 0 : cps->live->id);
      h->num(cps->procAcc);
      h->int_(cps->nth);
      h->int_(cps->nextPeriodic);
      h->int_(cps->prog->cost->credits);
      h->int_(p->copy->until);
    }
    // Objectives (M5): buffs held and the state of the Programs they grant.
    h->int_(p->relayCredits);
    h->int_(p->buffs.length());
    for (const auto& b : p->buffs) {
      h->str(b->name);
      h->int_(b->until);
    }
    h->int_(p->granted.length());
    for (const auto& ps : p->granted) {
      h->int_(ps->prog->keyHash);
      h->int_(ps->charges);
      h->num(ps->fill);
      h->int_(ps->live == base::none ? 0 : ps->live->id);
      h->num(ps->procAcc);
      h->int_(ps->nth);
      h->int_(ps->nextPeriodic);
    }
  }
  h->int_(world->relay->owner);
  h->int_(world->relay->lockedUntil);
  h->int_(world->relay->capTeam);
  h->int_(world->relay->capTicks);
  h->int_(world->wrecker->respawnTick);
  h->int_(world->wrecker->takenBy);
  h->int_(world->wrecker->lane);
  h->int_(world->wrecker->joinTick);
  h->int_(world->wrecker->retargetTick);
  for (const auto& t : world->wrecker->hitAt) h->int_(t);
  for (const auto& t : world->teams) {
    h->int_(t->nextAlias);
    const auto aliases = base::Array<double>::from(t->entityOfAlias.keys()).sort([](double a, double b) { return a - b; });
    h->int_(aliases.length());
    for (double ai = 0; ai < aliases.length(); ai++) {
      const auto al = aliases[ai];
      h->int_(al);
      h->int_(t->entityOfAlias.get(al).orElse(0));
    }
  }
  for (const auto& l : world->lanes) h->int_(l->wavesSpawned);
  for (const auto& c : world->camps) {
    h->int_(c->respawnTick);
    h->int_(c->members.length());
    for (double mi = 0; mi < c->members.length(); mi++) h->int_(c->members[mi]);
  }
  h->int_(world->commandBuffer.length());
  for (const auto& env : world->commandBuffer) {
    h->int_(env->seat);
    h->int_(env->seq);
    h->int_(env->window);
    const auto cmd = env->cmd;
    h->str(base::str(CL_GET(cmd, type)));
    if (const auto cmdMove = cmd.tryAs<CommandMove>()) {
      h->num(cmdMove->x);
      h->num(cmdMove->y);
    } else if (const auto cmdAttack = cmd.tryAs<CommandAttack>()) {
      h->num(cmdAttack->target);
      h->bool_(cmdAttack->allowOwn.orElse(false));
      h->bool_(cmdAttack->keep.orElse(false));
    } else if (const auto cmdCast = cmd.tryAs<CommandCast>()) {
      h->str(cmdCast->program);
      h->num(cmdCast->target.orElse(-1));
      h->num(cmdCast->x.orElse(-1));
      h->num(cmdCast->y.orElse(-1));
    } else if (cmd.is<CommandCommit>() || cmd.is<CommandQuote>()) {
      // Untrusted data that has not been checked yet: hashed as the text it would be logged as.
      const auto build = cmd.is<CommandCommit>() ? cmd.as<CommandCommit>()->build : cmd.as<CommandQuote>()->build;
      h->str(build.isUndefined() ? "" : base::stringify(build));
      if (const auto cmdCommit = cmd.tryAs<CommandCommit>(); cmdCommit && cmdCommit->quote) {
        h->num(cmdCommit->quote->revision);
        h->num(cmdCommit->quote->cost);
        h->num(cmdCommit->quote->refund.orElse(0));
      }
    }
  }
  return h->digest();
}

}  // namespace cl::sim
