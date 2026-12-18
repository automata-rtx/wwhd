// FORK: paired collision samples for actors whose choices and hit readers
// run only at the original boundary. Owned by cCcSState::ChkAtTg.
// No replay of callbacks or saved pointers. Both objects must exist in
// this Move and pass the normal game collision masks and final veto.
#pragma once
#include "d/fork_blade_server.h"
#include "d/fork_projectile_server.h"
#include "d/fork_boss_guard.h"
#include "d/fork_boss_live.h"

namespace fork60::boss {
inline bool encounter(short p) {
    switch (p) {
    case 0xea: case 0xeb: case 0xec: case 0xed: case 0xee: // Gohma, Kalle, Helmaroc
    case 0xf0: case 0xf1: case 0xd3: case 0xd9: case 0xda: // Gohdan, Phantom, Jalhalla, Molgera
    case 0xf3: case 0xf4: case 0xf5: case 0xf6: // Puppet forms, Ganondorf
    case 0x1c0: case 0xf2: // Puppet strings and Phantom's separate magic shots
    case 0xd4: // Only Jalhalla's split Poes, checked by link() below.
        return true;
    default: return false;
    }
}

// d_cc_d.cpp, dCcD_{Sph,Cyl,Cps} shape attribute tables. Only the
// coordinate words change during a narrow-phase query. All game callbacks
// and hit records see the original live objects.
struct Pose {
    unsigned kind;
    float p[7];
    // Capsule::mRadius follows the line vtable at +0x18 (d_cc_d.cpp).
    // Never interpret or overwrite that pointer as a coordinate.
    static unsigned offset(unsigned word) { return word==6 ? 0x134 : 0x118+word*4; }
    unsigned words() const {
        return kind == 0x1004B258 ? 4 : kind == 0x1004B160 ? 5 :
               kind == 0x1004AF70 ? 7 : 0;
    }
    bool read(unsigned obj) {
        kind = gabi::load<unsigned>(obj+0x114);
        const unsigned n = words();
        if (!n) return false;
        for (unsigned i=0; i<n; ++i) {
            p[i] = gabi::load<float>(obj+offset(i));
            if (!__builtin_isfinite(p[i])) return false;
        }
        return p[n==7 ? 6 : 3] > 0 && (n!=5 || p[4]>0);
    }
    void write(unsigned obj) const {
        for (unsigned i=0; i<words(); ++i)
            gabi::store<float>(obj+offset(i),p[i]);
    }
    // A parked shape, changing size or detached part must never generate
    // a sweep across the room. Require overlapping positions of each cap.
    bool between(const Pose& from, const Pose& to) {
        if (from.kind != to.kind) return false;
        kind=from.kind;
        const unsigned n=words(), end=n==7 ? 6 : 3;
        for (unsigned i=end; i<n; ++i) {
            if (from.p[i]!=to.p[i]) return false;
            p[i]=to.p[i];
        }
        const float diameter=2*p[end];
        for (unsigned i=0;i<end;i+=3) {
            float distance=0;
            for (unsigned j=i; j<i+3; ++j) {
                const float delta=to.p[j]-from.p[j];
                distance+=delta*delta;
                p[j]=from.p[j]+delta*.5f;
            }
            if (!(distance<=diameter*diameter)) return false;
        }
        return true;
    }
};

struct Sample {
    unsigned object, actor, process, params, types, profile, power;
    unsigned status, gameFlags, callback, material, parent;
    unsigned joint;
    float eye[3], origin[3];
    short facing;
    unsigned direction;
    Pose shape;
    // Joint centres on different local offsets may be following an arc.
    // Two endpoints do not define that arc. Only accept a fixed centre
    // or an unchanged local offset travelling with the actor.
    bool translated(const Pose& now) const {
        if (now.kind!=shape.kind) return false;
        bool stationary=true, rigid=true;
        for (unsigned j=0;j<(shape.words()==7?6u:3u);++j) {
            stationary &= now.p[j]==shape.p[j];
            const auto axis=j%3;
            const float x=gabi::load<float>(actor+0x314+4*axis);
            rigid &= now.p[j]-x==shape.p[j]-origin[axis];
        }
        return stationary || rigid;
    }
    static unsigned link(short p, unsigned a) {
        return p==0xd4 ? gabi::load<unsigned>(a+0x488) : 0;
    }
    bool continuous(cCcD_Obj* obj, bool attack) const {
        const unsigned info=object+(attack?0x50:0x94);
        if (joint && (gabi::load<unsigned short>(actor+0x3d4)!=joint-1 ||
                      gabi::load<short>(actor+0x3e4))) return false;
        return status==gabi::ea(obj->mStts.get()) && gameFlags==gabi::load<unsigned>(info) &&
               callback==gabi::load<unsigned>(info+8) && material==gabi::load<unsigned>(info+0x1c) &&
               parent==link(profile,actor);
    }
    bool same(cCcD_Obj* obj, blade::Id id, short p, bool attack) const {
        return object==gabi::ea(obj) && actor==id.actor && process==id.process &&
               profile==unsigned(p) && continuous(obj,attack) && (attack ?
                params==obj->mObjAt.mSPrm && types==obj->mObjAt.mType && power==obj->mObjAt.mAtp :
                params==obj->mObjTg.mSPrm && types==obj->mObjTg.mType);
    }
};

// Key by collider AND participant. A head and a weak spot need separate
// records. Store numbers only and never dereference an old guest address.
template<unsigned capacity> struct Bank {
    Sample slots[capacity];
    unsigned count, step, server;
    void begin(unsigned address, unsigned now) {
        count=0;
        step=now;
        server=address;
    }
    void add(cCcD_Obj* obj, bool attack, bool closing) {
        if (!obj || count==capacity || (obj->mFlags & cCcD_BsRevHit_e)) return;
        const auto id=blade::owner(obj);
        if (!id.actor) return;
        const auto p=gabi::load<short>(id.actor+14);
        const auto offset=gabi::ea(obj)-id.actor;
        if (closing) {
            if (!encounter(p) || blade::swordOnly(p,offset)) return;
        } else if (attack) {
            if (!(p==0xa8 && (offset==0x78bc || offset==0x7b1c || offset==0x7c54 || offset==0x7d8c)) &&
                !(p==0x1d8 && offset==0x4b8) && !(p==0x1b0 && offset==0x262c8)) return;
        } else if (p!=0xa8 || offset!=0x765c) return;
        if (gabi::load<unsigned>(id.actor+4)!=id.process || t60_held(id.process)) return;
        auto& s=slots[count];
        s.object=gabi::ea(obj);
        s.actor=id.actor;
        s.profile=p;
        s.process=id.process;
        s.parent=Sample::link(p,id.actor);
        if (s.parent==0xffffffffu) return;
        const unsigned info=s.object+(attack?0x50:0x94);
        s.status=gabi::ea(obj->mStts.get());
        s.gameFlags=gabi::load<unsigned>(info);
        s.callback=gabi::load<unsigned>(info+8);
        s.material=gabi::load<unsigned>(info+0x1c);
        s.params=attack ? obj->mObjAt.mSPrm : obj->mObjTg.mSPrm;
        s.types=attack ? obj->mObjAt.mType : obj->mObjTg.mType;
        s.power=attack ? unsigned(obj->mObjAt.mAtp) : 0;
        for (unsigned i=0;i<3;++i) {
            s.eye[i]=gabi::load<float>(id.actor+0x37c+4*i);
            s.origin[i]=gabi::load<float>(id.actor+0x314+4*i);
        }
        s.direction=attack ? 0 : gabi::load<unsigned>(s.object+0xd8);
        s.facing=gabi::load<short>(id.actor+0x32a);
        if (!attack && (s.gameFlags&9)==9 && s.direction) {
            if (p!=0xa8 || s.direction!=id.actor+0x6996) return;
            s.facing=gabi::load<short>(s.direction);
        }
        if (!(s.params & 1) || !s.shape.read(s.object)) return;
        s.joint=0;
        // Kalle's rotating chain sphere changes anatomical identity
        // each closing update. Save the prior pose of the NEXT joint,
        // not the sphere on the joint that was just checked.
        if (p==0xec && offset==0x960) {
            if (gabi::load<short>(id.actor+0x3e4) || s.shape.kind!=0x1004B258) return;
            const unsigned next=(gabi::load<unsigned short>(id.actor+0x3d4)+1u)&0xffff;
            s.joint=next+1;
            const unsigned pos=id.actor+0x440+0x1c*(3+4*(next&3));
            for (unsigned j=0;j<3;++j) s.shape.p[j]=gabi::load<float>(pos+4*j);
        }
        ++count;
    }
    const Sample* find(cCcD_Obj* obj, blade::Id id, short p, bool attack) const {
        for (unsigned i=0; i<count; ++i)
            if (slots[i].same(obj,id,p,attack)) return &slots[i];
        return nullptr;
    }
};
struct Samples {
    Bank<0x100> at;
    Bank<0x300> tg;
    void save(cCcSState* scene, bool closing) {
        // Frozen steps have no Move. Live omissions still break the
        // sequence, and every target must pass its usual identity checks.
        const auto addr=gabi::ea(scene), now=hit_clock::stamp();
        at.begin(addr,now);
        tg.begin(addr,now);
        for (int i=0;i<scene->mObjAtCount;++i) at.add(scene->mpObjAt[i].get(),true,closing);
        for (int i=0;i<scene->mObjTgCount;++i) tg.add(scene->mpObjTg[i].get(),false,closing);
    }
};
static Samples previous{}, midpoint{};

// One result slot per native target. Once an earlier hit actually
// populated that slot, a later query cannot replace it before the reader.
static unsigned won[0x300];
struct Interval {
    bool paired;
    explicit Interval(cCcSState* scene) {
        live.start(scene);
        const unsigned now=hit_clock::stamp(), address=gabi::ea(scene);
        paired=blade::active() && t60::tick30() && (previous.at.count || previous.tg.count) &&
               previous.at.server==address && midpoint.at.server==address &&
               now-previous.at.step==2 && now-midpoint.at.step==1;
        if (paired) for (int j=0;j<scene->mObjTgCount;++j) won[j]=0;
    }
    void finish(cCcSState* scene) const {
        if (!blade::active()) {
            previous.at.server=midpoint.at.server=0;
            return;
        }
        if (t60::tick30()) previous.save(scene,true);
        else midpoint.save(scene,false);
    }
};

// A second physical query, never a second delivery for the pair.
// Compare the real halfway Link/weapon pose to the corresponding boss
// position. Only interpolate a still-active part across consecutive
// registrations. Keep the ordinary test for activation, replacement,
// teleports, held actors, reflections and changes in collision masks.
struct Pair {
    unsigned at=0, tg=0;
    Pose oldAt, oldTg, halfAt, halfTg;
    bool ready=false, splitBlade=false, splitShot=false;
    GuardView guard{};
    bool shield(const Sample& a,const Sample& b,bool outgoing) {
        if ((b.gameFlags&9)!=9) return true;
        if (b.direction!=gabi::load<unsigned>(tg+0xd8)) return false;
        if (!outgoing && b.facing!=gabi::load<short>(b.actor+0x32a)) return false;
        guard.source=at; guard.target=tg; guard.yaw=b.facing;
        for (unsigned i=0;i<3;++i) {
            const auto& boss=outgoing?a:b;
            const float end=gabi::load<float>(boss.actor+0x37c+4*i);
            const float center=boss.eye[i]+(end-boss.eye[i])*.5f;
            guard.delta[i]=outgoing?center-b.eye[i]:a.eye[i]-center;
        }
        return true;
    }
    template<class Send> void deliver(Send send) const {
        const auto saved=wwhd_fork_boss_guard;
        wwhd_fork_boss_guard=guard;
        send();
        wwhd_fork_boss_guard=saved;
    }
    bool prepare(cCcD_Obj* a, cCcD_Obj* b, const blade::Sweep& sword,
                 const projectile::Sweep& shot) {
        auto x=blade::owner(a), y=blade::owner(b);
        if (!x.actor || !y.actor) return false;
        const auto pa=gabi::load<short>(x.actor+14), pb=gabi::load<short>(y.actor+14);
        const bool outgoing=encounter(pa) && pb==0xa8 && gabi::ea(b)==y.actor+0x765c;
        if (!outgoing && !encounter(pb)) return false;
        if (!outgoing && !sword.paired && !shot.prior) return false;
        if (t60_held(x.process) || t60_held(y.process) ||
            gabi::load<unsigned>(x.actor+4)!=x.process || gabi::load<unsigned>(y.actor+4)!=y.process ||
            ((a->mFlags|b->mFlags)&cCcD_BsRevHit_e)) return false;
        at=gabi::ea(a);
        tg=gabi::ea(b);
        const auto* first=(outgoing ? previous : midpoint).at.find(a,x,pa,true);
        const auto* second=(outgoing ? midpoint : previous).tg.find(b,y,pb,false);
        if (!second || !oldTg.read(tg) || !oldAt.read(at)) return false;
        if (outgoing) {
            if (!first || second->shape.kind!=oldTg.kind || !first->translated(oldAt) ||
                !halfAt.between(first->shape,oldAt)) return false;
            halfTg=second->shape;
        } else {
            if (!second->translated(oldTg) || !halfTg.between(second->shape,oldTg)) return false;
            if (!first) {
                // The two trailing capsules start at the first active
                // tip. Neither existed when the attack opened.
                splitBlade=sword.paired && sword.extra && blade::history.started;
                return splitBlade;
            }
            if (first->shape.kind!=oldAt.kind) return false;
            halfAt=first->shape;
            splitBlade=sword.paired;
            splitShot=shot.prior!=nullptr;
        }
        if (!shield(*first,*second,outgoing)) {
            splitBlade=splitShot=false;
            return false;
        }
        ready=true;
        return true;
    }
    template<class Cross> unsigned cross(Cross test, bool arrow, const cXyz& hit) const {
        if (!ready) return 0;
        halfAt.write(at);
        halfTg.write(tg);
        unsigned result=test();
        if (result && arrow && !hybridArrow::onSegment(*gabi::at<cXyz>(at+0x118),
                *gabi::at<cXyz>(at+0x124),hit)) result=0;
        oldTg.write(tg);
        oldAt.write(at);
        return result;
    }
};

// An animation can naturally finish its active frames before the second
// registration. The original player path clears the set bit in that case.
// Recover ONLY the already sampled geometry, never the wind-down pose.
// A live player body, same procedure, item, cut and unspent part are
// mandatory. A new attack, state change, script takeover or deletion wins.
template<class Deliver>
inline void ending(cCcSState* scene, Deliver deliver) {
    const auto& h=blade::history;
    const unsigned actor=h.link.actor;
    if (!actor || !h.paired(h.link,h.slot) || !midpoint.at.count || !h.cut) return;
    bool live=false;
    for (int k=0;k<scene->mObjTgCount;++k) {
        auto* body=scene->mpObjTg[k].get();
        if (body && gabi::ea(body)==actor+0x765c && (body->mObjTg.mSPrm & 1) &&
            blade::owner(body).same(h.link)) { live=true; break; }
    }
    if (!live || gabi::load<unsigned>(actor+4)!=h.link.process ||
        gabi::load<short>(actor+14)!=0xa8 || t60_held(h.link.process) ||
        gabi::load<unsigned char>(actor+0x3ac)!=h.cut ||
        gabi::load<unsigned>(actor+0x65f0)!=h.proc ||
        gabi::load<unsigned short>(actor+0x69b0)!=h.item) return;
    for (int k=0;k<scene->mObjAtCount;++k) {
        auto* at=scene->mpObjAt[k].get();
        if (at && blade::owner(at).same(h.link) && (at->mObjAt.mSPrm&1)) return;
    }
    for (unsigned i=0;i<midpoint.at.count;++i) {
        const auto& s=midpoint.at.slots[i];
        if (s.actor!=actor || s.process!=h.link.process || s.object<h.slot) continue;
        const unsigned off=s.object-h.slot;
        if (off && (h.slot==actor+0x78bc || (off!=0x138 && off!=0x270))) continue;
        auto* a=gabi::at<cCcD_Obj>(s.object);
        const unsigned flags=a->mObjAt.mSPrm;
        if ((flags&1) || (flags|1u)!=s.params || (a->mObjAt.mRPrm&1) ||
            a->mObjAt.mType!=s.types || a->mObjAt.mAtp!=s.power ||
            !blade::owner(a).same(h.link) || !s.continuous(a,true) || (a->mFlags&cCcD_BsRevHit_e)) continue;
        Pose saved{};
        if (!saved.read(s.object) || saved.kind!=s.shape.kind) continue;
        for (int j=0;j<scene->mObjTgCount;++j) {
            if (fork60::boss::live.target(j)) continue;
            auto* b=scene->mpObjTg[j].get();
            if (!b || !(b->mObjTg.mSPrm&1) || (b->mObjTg.mRPrm&1) ||
                (b->mFlags&cCcD_BsRevHit_e)) continue;
            const auto id=blade::owner(b);
            if (!id.actor || gabi::load<unsigned>(id.actor+4)!=id.process) continue;
            const short p=gabi::load<short>(id.actor+14);
            if (!encounter(p) || t60_held(id.process) || h.delivered(id)) continue;
            const auto* last=previous.tg.find(b,id,p,false);
            Pair pair{};
            pair.at=s.object;
            pair.tg=gabi::ea(b);
            if (!last || !pair.oldTg.read(pair.tg) || !last->translated(pair.oldTg) ||
                !pair.halfTg.between(last->shape,pair.oldTg) || !pair.shield(s,*last,false)) continue;
            pair.oldAt=saved;
            pair.halfAt=s.shape;
            pair.ready=true;
            a->mObjAt.mSPrm=s.params;
            deliver(a,b,pair);
            a->mObjAt.mSPrm=unsigned(a->mObjAt.mSPrm)&~1u;
            if ((b->mObjTg.mRPrm&1) && b->mObjTg.mHitObj.get()==a) won[j]=pair.tg;
        }
    }
}
} // namespace fork60::boss
