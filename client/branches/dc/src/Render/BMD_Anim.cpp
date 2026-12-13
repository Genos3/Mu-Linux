// BMD_Anim.cpp
//
// BMD animation tick + per-character animation dispatch.
//
//   BMD__PlayAnimation @ 0x00440AA0 — BMD::PlayAnimation (a.k.a. BMD_AnimTick).
//                                Advances frame counter on a model's current
//                                action. Wraps for looping actions, clamps for
//                                non-looping. Called by CharacterAnimation +
//                                others.
//   CharacterAnimation @ 0x00448600 — per-character per-frame animation tick.
//                                Reads model action speed, applies multipliers
//                                (fast-walk + action-63 slowdown), then calls
//                                BMD__PlayAnimation. Without this, character entities
//                                stay frozen in their initial frame.

#include "stdafx.h"
#include "Model/ModelTypes.h"
#include "globals.h"
#include "functions.h"
#include "Entity/EntityView.h"

// BMD__PlayAnimation @ 0x00440AA0 — BMD::PlayAnimation (__thiscall, 7 args in original)
// Advances animation frame counter (*AnimationFrame) by Speed each call. If the frame
// crosses an integer boundary, saves PriorAction/PriorFrame. Wraps or clamps based on
// the action's loop flag (byte at action+0). Returns true if still playing, false when
// a non-looping action has ended.
//
// Per-frame logic (from Ghidra @ 0x00440aa0):
//   this+0x26 (short) : hasAnimations flag
//   this+0xa0 (byte)  : current action index
//   this+0x30 (int)   : actions array base (stride 0x10, frameCount at +8, loop at +0)
//   this+0xa4 (float) : current frame (duplicated)
//   this+0xa8 (short) : current frame rounded
//   1.0f / FloatZeroBBits : frame/time constants (typically 1.0f)
//   0.01f                : terminal offset (0.001f)
//
// NOTE: original is __thiscall with extra Origin[3]/Angle[3] params that are unused in
// the body. Our forward-decl in functions.h takes 5 args (__cdecl, this passed as arg1).
bool __cdecl BMD__PlayAnimation(void *This, float *AnimationFrame, float *PriorAnimationFrame,
                          void *PriorAction, float Speed) {
    // 00440AA0 initializes its return to true and changes it to false only
    // when the frame reaches a terminal/loop boundary.
    bool stillPlaying = true;
    if (!This || !AnimationFrame) return true;
    BMD* model = AsModel(This);
    if (model->NumActions <= 0 || !model->Actions) return true;  // model has no animations
    BYTE action = model->CurrentAction;
    uintptr_t actionsAddress = reinterpret_cast<uintptr_t>(model->Actions);
    // Guarda propia: la tabla puede ser basura si el slot fue parcialmente
    // inicializado (ej. particle pool con stale data). Sólo se descartan
    // direcciones bajas: en Linux x86 el heap puede estar por encima de 2 GB.
    if (actionsAddress < 0x100000u) return true;
    // DESVIACION: IDA indexa sin acotar; con una accion fuera de la tabla lee memoria ajena.
    if (action >= model->NumActions) return true;
    const ModelAnimationAction& actionData =
        reinterpret_cast<const ModelAnimationAction*>(model->Actions)[action];
    short frameCount = actionData.FrameCount;
    if (frameCount <= 1) return true;

    int priorIntFrame = (int)*AnimationFrame;
    *AnimationFrame += Speed;
    int newIntFrame = (int)*AnimationFrame;
    if (priorIntFrame != newIntFrame) {
        if (PriorAction) *(BYTE*)PriorAction = action;
        if (PriorAnimationFrame) *PriorAnimationFrame = (float)priorIntFrame;
    }
    if (*AnimationFrame <= 0.0f) {
        *AnimationFrame = ((float)frameCount - 1.0f) + *AnimationFrame;
    }
    if (actionData.Loop == 0) {
        // Looping action
        int loopLen = (int)frameCount - (actionData.LockPositions != 0 ? 1 : 0);
        if ((float)loopLen <= *AnimationFrame) {
            stillPlaying = false;
            int intF = (int)*AnimationFrame;
            *AnimationFrame = (*AnimationFrame - (float)intF) + (float)(intF % loopLen);
        }
    } else {
        // Non-looping action: clamp near end
        if ((float)frameCount <= *AnimationFrame) {
            stillPlaying = false;
            *AnimationFrame = (float)frameCount - 0.01f;
        }
    }
    model->CurrentAnimation = *AnimationFrame;
    model->CurrentAnimationFrame = (short)(int)*AnimationFrame;
    return stillPlaying;
}

// ── CharacterAnimation @ 0x00448600 (port of IDA decomp, anti-tamper stripped) ─
// Per-character animation tick: reads model action speed, applies multipliers,
// then calls BMD__PlayAnimation (BMD_AnimTick) which advances entity[+0x108] (frame).
// Without this, character entities stay frozen in their initial frame.
//
// IDA original (sub_448600): hash-table reference-count of `c+770` on entry/exit
// — pure anti-tamper obfuscation, omitted here. Real work is the speed calc
// and the sub_440AA0 call.
extern "C" bool __cdecl CharacterAnimation(intptr_t c, intptr_t o)
{
    short type = AsObject(o)->Type;
    BMD* model = AsModel((uintptr_t)ModelsBase) + type;
    float speed = 0.0f;

    // OpenMonsterModel writes the action table using this runtime layout.
    short actionCount = model->NumActions;
    BYTE  modelAction = AsObject(o)->CurrentAction;  // entity[+0x105] — current action
    ModelAnimationAction* actions = reinterpret_cast<ModelAnimationAction*>(model->Actions);
    if (actionCount > 0 && actions &&
        reinterpret_cast<uintptr_t>(actions) >= 0x100000u && modelAction < actionCount) {
        speed = actions[modelAction].Speed;
        if (speed < 0.0f) speed = 0.0f;
        // c[847] (==entity[+0x34F]): "fast walk" flag → 1.5× for actions 3..4
        if (AsCharacter(c)->Change) {
            BYTE act = AsObject(o)->CurrentAction;
            if (act >= 3 && act <= 4) speed *= 1.5f;
        }
        // Action 63 with frame > 6.0 → half speed (anim slow-down at end)
        if (AsObject(o)->CurrentAction == 63 && AsObject(o)->AnimationFrame > 6.0f) speed *= 0.5f;
    }

    // IDA: AttackStage (0x00448930) default: el ataque sale cuando el frame de una
    // acción 34..91 llega a 5, y el disparo (MoveCharacter) exige que la acción
    // siga siendo de ataque. DESVIACIÓN: con la velocidad de ataque de MuEmu
    // (F3/E1) el avance por tick puede pasar del frame 5 al final de la acción
    // en un solo tick (arco a 535: 0 -> 2.44 -> 4.88 -> fin), y el héroe vuelve
    // a quieto sin disparar. Si el avance va a cruzar el 5, en este tick avanza
    // sólo hasta 5, como IDA frena en 5 a Penetration (skill 52). Quedan fuera
    // los skills con etapas propias en AttackStage.
    if (type == 390 && EntityView((const void*)c).Kind() == EntityView::PlayerKind &&
        modelAction >= 34 && modelAction <= 91 && AsCharacter(c)->SkillStage != 0) {
        const BYTE skill = AsCharacter(c)->Skill;
        const bool ownStages = skill == 43 || skill == 47 || skill == 48 || skill == 49 ||
                               skill == 52 || skill == 55 || skill == 56;
        if (!ownStages && AsObject(o)->AnimationFrame < 5.0f &&
            AsObject(o)->AnimationFrame + speed > 5.0f) {
            speed = 5.0f - AsObject(o)->AnimationFrame;
        }
    }

    // BMD__PlayAnimation(model, &frame, &priorFrame, &priorAction, speed) — advances frame.
    // (IDA passes 7 args incl. Pos=o+16, HeadAngle=o+28; our 5-arg variant ignores them.)
    bool bPlaying = BMD__PlayAnimation(
        model, &AsObject(o)->AnimationFrame, &AsObject(o)->PriorAnimationFrame,
        &AsObject(o)->PriorAction, speed);

    return bPlaying;
}
