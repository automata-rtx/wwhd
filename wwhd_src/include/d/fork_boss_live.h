// FORK: direct boss contacts in cCcSState::ChkAtTg. Never infer a pose for
// a part that already participated in the physical Move. A native miss is
// just as authoritative as a hit. Object addresses alone can be reused.
#pragma once
#include "d/fork_blade_server.h"

namespace fork60::boss {
inline bool participant(short p) {
    switch (p) {
    case 0xea: case 0xeb: case 0xec: case 0xed: case 0xee: case 0xef:
    case 0xf0: case 0xf1: case 0xf2: case 0xf3: case 0xf4: case 0xf5: case 0xf6:
    case 0xd0: case 0xd2: case 0xd3: case 0xd4: case 0xd9: case 0xda:
    case 0xe1: case 0xe2: case 0x1c0: case 0x64: case 0xcc: case 0xcd: case 0xcf:
        return true;
    default: return false;
    }
}
struct Member {
    blade::Id owner;
    short profile;
    bool read(cCcD_Obj* obj) {
        if (!obj) return false;
        owner=blade::owner(obj);
        if (!owner.actor) return false;
        profile=gabi::load<short>(owner.actor+14);
        if (!participant(profile) || gabi::load<unsigned>(owner.actor+4)!=owner.process ||
            t60_held(owner.process)) return false;
        if (profile==0xd4 && gabi::load<unsigned>(owner.actor+0x488)==~0u) return false;
        if (profile==0xcf && gabi::load<unsigned char>(owner.actor+0x3ee)!=10) return false;
        if (profile==0xcd) {
            const unsigned kind=gabi::load<unsigned char>(owner.actor+0x544);
            if (kind!=4 && kind!=5) return false; // Only Mothula's children
        }
        return true;
    }
    bool sameActor(const Member& other) const {
        return profile==other.profile && owner.same(other.owner);
    }
};
template<unsigned N> struct Registered {
    Member entries[N];
    unsigned count;
    bool live[N];
    bool saw(const Member& part) const {
        for (unsigned j=0;j<count;++j)
            if (entries[j].sameActor(part)) return true;
        return false;
    }
    template<class List, unsigned M> void scan(List list, int n, bool first, const Registered<M>& other) {
        if (first) count=0;
        for (int i=0;i<n;++i) {
            live[i]=false;
            Member part{};
            if (!part.read(list[i].get())) continue;
            if (first) {
                if (!saw(part)) entries[count++]=part;
                live[i]=true;
            } else {
                // A hand, eye or weapon can be disabled at mid-step, then
                // reappear at close. The actor's other active parts prove
                // the absence was real. Never synthesize a hit in the gap.
                // Per-part delivery history remains separate from this gate.
                live[i]=saw(part) || other.saw(part);
            }
        }
    }
};
struct LiveParts {
    Registered<0x100> attacks;
    Registered<0x300> targets;
    unsigned server, step;
    bool valid, first;
    // Body attacks often have many shapes. The original contact delivers
    // once per victim per attack. A veto does not use that opportunity.
    struct BodyHit { blade::Id source, target; unsigned part, type; };
    BodyHit hits[0x300];
    unsigned count;
    void start(cCcSState* scene) {
        valid=false;
        if (!blade::active()) { server=0; return; }
        const unsigned now=hit_clock::stamp(), address=gabi::ea(scene);
        first=!t60::tick30();
        if (first) {
            step=now;
            server=address;
            count=0;
        } else {
            if (!server || server!=address || now-step!=1) { server=0; return; }
            server=0;
        }
        attacks.scan(scene->mpObjAt,scene->mObjAtCount,first,targets);
        targets.scan(scene->mpObjTg,scene->mObjTgCount,first,attacks);
        valid=true;
    }
    bool attack(int i) const { return valid && attacks.live[i]; }
    bool target(int i) const { return valid && targets.live[i]; }
    bool spent(cCcD_Obj* at,cCcD_Obj* tg) const {
        if (first || !count) return false;
        const auto x=blade::owner(at), y=blade::owner(tg);
        for (unsigned i=0;i<count;++i) {
            const auto& h=hits[i];
            if (h.source.same(x) && h.target.same(y) && h.part==gabi::ea(tg) &&
                h.type==at->mObjAt.mType) return true;
        }
        return false;
    }
    void accepted(cCcD_Obj* at,cCcD_Obj* tg) {
        if (!first || count==0x300) return;
        const auto y=blade::owner(tg);
        if (y.actor) hits[count++]={blade::owner(at),y,gabi::ea(tg),at->mObjAt.mType};
    }
};
static LiveParts live{};
} // namespace fork60::boss
