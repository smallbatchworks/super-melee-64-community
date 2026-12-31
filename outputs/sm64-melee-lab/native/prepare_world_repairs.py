def fighter_shadow_sources(read):
    files={}
    header='src/game/shadow.h'
    text=read(header)
    if 'SHADOW_CIRCLE_FIGHTER' not in text:
        text=text.replace('SHADOW_CIRCLE_PLAYER = 99','SHADOW_CIRCLE_PLAYER = 99,\n    SHADOW_CIRCLE_FIGHTER = 100',1)
    files[header]=text
    name='src/game/shadow.c'
    text=read(name)
    def guard_void(src):
        # Retain a little more tolerance for the interpolated moving floor.
        src=src.replace('smb_fighter_shadow ? 73.0f','smb_fighter_shadow ? 48.0f').replace('smb_fighter_shadow ? 63.0f','smb_fighter_shadow ? 48.0f')
        src=src.replace('yPosVtx = expected + 3.0f;', 'yPosVtx = expected + 5.0f;')
        needle='    if (pfloor != NULL) {'
        guard='    if (smb_fighter_shadow && (!pfloor || pfloor->type == SURFACE_DEATH_PLANE)) return NULL;'
        if guard in src:return src
        i=src.index(needle,src.index('create_shadow_below_xyz_internal'))
        return src[:i]+guard+'\n'+src[i:]
    if 'smb_fighter_shadow' in text:
        text=guard_void(text)
        files[name]=text
        return files
    init='s8 init_shadow(struct Shadow *s,'
    assert text.count(init)==1
    text=text.replace(init,'''static int smb_fighter_shadow;

'''+init,1)
    text=text.replace('s->parentX, s->parentY, s->parentZ, &floorGeometry',
        's->parentX, s->parentY - (smb_fighter_shadow ? 73.0f : 0.0f), s->parentZ, &floorGeometry',1)
    text=text.replace('s.parentY + 1, *zPosVtx, &dummy',
        's.parentY + 1 - (smb_fighter_shadow ? 63.0f : 0.0f), *zPosVtx, &dummy',1)
    vertex='    calculate_vertex_xyz(index, s, &xPosVtx, &yPosVtx, &zPosVtx, shadowVertexType);'
    assert text.count(vertex)==1
    text=text.replace(vertex,vertex+'''
    if (smb_fighter_shadow) {
        /* Use the support at each sample to fade a shadow over actual edges,
         * allowing for quantized and slightly offset render/collision meshes. */
        if (!gShadowAboveWaterOrLava) {
            f32 expected = extrapolate_vertex_y_position(s, xPosVtx, zPosVtx);
            f32 mismatch = fabsf(yPosVtx - expected);
            if (mismatch > 5.0f) {
                solidity = (u8)(solidity * fmaxf(0.0f, 1.0f - (mismatch - 5.0f) / 18.0f));
            }
            yPosVtx = expected + 3.0f;
        }
        make_shadow_vertex_at_xyz(vertices, index, xPosVtx - s.parentX, yPosVtx - s.parentY,
                                  zPosVtx - s.parentZ, solidity, shadowVertexType);
        return;
    }
''',1)
    for argument in ('playerIndex','isLuigi'):
        original=f'switch (correct_shadow_solidity_for_animations({argument}, solidity, &shadow))'
        text=text.replace(original,f'switch (smb_fighter_shadow ? SHADOW_SOLIDITY_NOT_YET_SET : correct_shadow_solidity_for_animations({argument}, solidity, &shadow))',1)
    signature='Gfx *create_shadow_below_xyz(f32 xPos, f32 yPos, f32 zPos, s16 shadowScale, u8 shadowSolidity,'
    start=text.index(signature)
    prefix,body=text[:start],text[start:]
    body=body.replace(signature,'static '+signature.replace('create_shadow_below_xyz','create_shadow_below_xyz_internal'),1)
    body=body.replace('find_floor(xPos, yPos, zPos, &pfloor)',
        'find_floor(xPos, yPos - (smb_fighter_shadow ? 73.0f : 0.0f), zPos, &pfloor)',1)
    text=prefix+body+'''
Gfx *create_shadow_below_xyz(f32 xPos, f32 yPos, f32 zPos, s16 shadowScale,
                             u8 shadowSolidity, s8 shadowType) {
    smb_fighter_shadow = shadowType == SHADOW_CIRCLE_FIGHTER;
    Gfx *shadow = create_shadow_below_xyz_internal(xPos, yPos, zPos, shadowScale,
        shadowSolidity, smb_fighter_shadow ? SHADOW_CIRCLE_PLAYER : shadowType);
    smb_fighter_shadow = 0;
    return shadow;
}
'''
    files[name]=guard_void(text)
    return files


def stamina_bowser_source(text):
    if 'smb_host_bowser_push' in text:return text
    declarations='''struct Object;
int smb_host_bowser_push(struct Object*);
void smb_host_bowser_cross_edge(struct Object*);
void smb_host_bowser_mine_damage(struct Object*);
int smb_host_bowser_melee_phase(const struct Object*);
int smb_host_bowser_melee_ko(const struct Object*);
'''
    launch=text.index('void bowser_fly_back_dead(void)')
    speed=text.index('    if (BITS)',launch)
    text=text[:speed]+text[speed:].replace('    if (BITS)',
        '''    if (smb_host_bowser_melee_ko(o))
        o->oForwardVel = -145.0f;
    else if (BITS)''',1)
    start=text.index('void bowser_act_hit_mine(void)')
    end=text.index('s32 bowser_set_anim_in_air',start)
    phase=text[start:end]
    phase=phase.replace('o->oForwardVel = -400.0f;','o->oForwardVel = smb_host_bowser_melee_phase(o) ? -155.0f : -400.0f;',1)
    phase=phase.replace('o->oVelY = 100.0f;','o->oVelY = smb_host_bowser_melee_phase(o) ? 77.0f : 100.0f;',1)
    phase=phase.replace('if (o->oHealth == 1)','if (o->oHealth == 1 && (!smb_host_bowser_melee_phase(o) || BITS))',1)
    text=text[:start]+phase+text[end:]
    mine='        if (o->oHealth <= 0)\n            o->oAction = 4;\n        else\n            o->oAction = 12;'
    assert text.count(mine)==1
    text=text.replace(mine,mine+'\n        smb_host_bowser_mine_damage(o);',1)
    action='CUR_OBJ_CALL_ACTION_FUNCTION' if 'CUR_OBJ_CALL_ACTION_FUNCTION(sBowserActions)' in text else 'cur_obj_call_action_function'
    exact=f'    {action}(sBowserActions);\n    cur_obj_move_standard(-78);'
    assert text.count(exact)==1
    update=exact.replace('    cur_obj_move_standard(-78);','''    int melee_push = smb_host_bowser_push(o);
    cur_obj_move_standard(melee_push == 1 ? 78 : -78);
    if (melee_push == 1) smb_host_bowser_cross_edge(o);
    if (melee_push && o->oAction != 4 && o->oAction != 12 && bowser_check_hit_mine()) {
        o->oHealth--;
        o->oAction = o->oHealth <= 0 ? 4 : 12;
        smb_host_bowser_mine_damage(o);
    }''')
    text=text.replace(exact,update,1)
    text=text.replace('    if (bowser_check_fallen_off_stage())',
                      '    if (!smb_host_bowser_melee_ko(o) && bowser_check_fallen_off_stage())',1)
    # Melee can finish Bowser while pivoting independently of his attack
    # lane. Nearby fighters should be able to trigger the reward dialog.
    before='&& abs_angle_diff(player->oMoveAngleYaw, angleToPlayer) > 0x6000'
    if before not in text:
        before='&& abs_angle_diff(gMarioObject->oMoveAngleYaw, o->oAngleToMario) > 0x6000'
    assert text.count(before)==1
    text=text.replace(before,'&& (smb_host_bowser_melee_ko(o) || '+before[3:]+')',1)
    return declarations+text


def stamina_bowser_hud_source(text):
    if 'static void render_bowser_portrait(void)' in text:
        # Retire the host-side raster now that the portrait uses the same
        # overlay renderer and materials as the other stock icons.
        start=text.index('#include "pc/sm64_bowser_portrait.inc"')
        end=text.index('void render_hud(void) {',start)
        text=text[:start]+text[end:]
        for condition in ('showHud','configHUD'):
            text=text.replace(f'        if ({condition}) render_bowser_portrait();\n\n','',1)
    if 'int smb_host_bowser_hud_row(void);' in text:
        for previous_offset in (32, 47):
            text = text.replace(f'(row ? {previous_offset} + 25 * (row - 1) : 0)', '(row ? 49 + 25 * (row - 1) : 0)')
        return text
    camera='void render_hud_camera_status(void) {'
    before,after=text.split(camera,1)
    position='    y = 205;'
    assert position in after
    after=after.replace(position,position+'''
    if (smb_host_bowser_health() >= 0) {
        int row = smb_host_bowser_hud_row();
        y = SCREEN_HEIGHT - 61 - (row ? 49 + 25 * (row - 1) : 0);
    }''',1)
    return 'int smb_host_bowser_health(void);\nint smb_host_bowser_hud_row(void);\n'+before+camera+after


def restore_snowman_pond_collision(source):
    # Previously prepared Classic worktrees may still have the swim override.
    import re
    return re.sub(r"\n            /\* SMB_SNOWMAN_POND:.*?\n            \}\n",
                  "\n", source, count=1, flags=re.S)


def royale_world_sources(read):
    """Keep story interactions, boss AI and the adventure HUD out of local fights."""
    terrain="src/engine/surface_load.c"
    result={terrain: restore_snowman_pond_collision(read(terrain))}
    # Skip the entire act selector script, including its transition and input
    # loop. Keep course bookkeeping and the normal Adventure path intact.
    level='src/game/level_update.c'
    s=read(level)
    if 'SMB ROYALE direct' not in s:
        anchor='        disable_warp_checkpoint();\n    }'
        at=s.index(anchor,s.index('s32 lvl_set_current_level('))+len(anchor)
        s=s[:at]+r'''
    extern int smb_royale_live(void);
    if (smb_royale_live()) {
        gCurrActNum = 1;
        fprintf(stderr, "SMB ROYALE direct level=%d act=1\n", gCurrLevelNum);
        return 0;
    }'''+s[at:]
        s='#include <stdio.h>\n'+s
    # Hidden Mario can cross a death plane while spectating a launched
    # fighter. Only the battle director may spend a stock or change maps.
    if 'SMB_ROYALE_NO_DEATH_WARP' not in s:
        anchor='s16 level_trigger_warp(struct MarioState *m, s32 warpOp) {'
        assert anchor in s
        s=s.replace(anchor,anchor+"""
    /* SMB_ROYALE_NO_DEATH_WARP */
    extern int smb_royale_live(void);
    if ((warpOp == WARP_OP_DEATH || warpOp == WARP_OP_WARP_FLOOR) && smb_royale_live()) return 0;""",1)
    result[level]=s
    for name in ('src/game/mario.c','src/game/hud.c','src/game/behaviors/bowser.inc.c'):
        s=read(name)
        if name.endswith('bowser.inc.c'):
            if 'smb_royale_hold_boss' not in s:
                anchor='void bhv_bowser_loop(void) {'
                assert anchor in s
                s=s.replace(anchor,anchor+"""
    extern int smb_royale_hold_boss(void);
    if(smb_royale_hold_boss()){
        o->header.gfx.node.flags |= GRAPH_RENDER_INVISIBLE;
        o->oIntangibleTimer=-1;
        o->oTimer=0;
        return;
    }
    extern int smb_royale_live(void);
    if(smb_royale_live() && (o->header.gfx.node.flags & GRAPH_RENDER_INVISIBLE)){
        o->header.gfx.node.flags &= ~GRAPH_RENDER_INVISIBLE;
        o->oIntangibleTimer=0;
    }""",1)
        elif 'smb_royale_live' not in s:
            if name.endswith('mario.c'):
                for call in ('mario_handle_special_floors(gMarioState);','mario_process_interactions(gMarioState);'):
                    s=s.replace(call,'if(!smb_royale_live()) '+call)
            else:
                s=s.replace('void render_hud(void) {','void render_hud(void) {\n    if(smb_royale_live())return;',1)
            s='int smb_royale_live(void);\n'+s
        if name.endswith('mario.c') and 'SMB_ROYALE_VOID_FRAME' not in s:
            # Coop checks for a null floor before dispatching the host, unlike Classic.
            anchor='if (gMarioState->floor == NULL && gMarioState->action != ACT_DEBUG_FREE_MOVE) {'
            if anchor in s:
                s=s.replace(anchor,anchor+"""
            /* SMB_ROYALE_VOID_FRAME: let the match keep ticking over the void. */
            if (!gMarioState->playerIndex && smb_royale_live()) smb_host_frame(gMarioState);""",1)
        result[name]=s
    return result


def world_repair_sources(read):
    result=fighter_shadow_sources(read)
    bowser='src/game/behaviors/bowser.inc.c'
    result[bowser]=stamina_bowser_source(read(bowser))
    hud='src/game/hud.c'
    result[hud]=stamina_bowser_hud_source(read(hud))
    result.update(royale_world_sources(lambda name: result[name] if name in result else read(name)))
    name='src/engine/behavior_script.c';s=read(name)
    declaration='struct Object;\nint smb_host_inhale_update_object(struct Object*);\n'
    if declaration not in s:
        at='void cur_obj_update(void) {'
        if s.count(at)!=1:raise ValueError('Inhale object update boundary')
        s=declaration+s.replace(at,at+'\n    if(gCurrentObject&&smb_host_inhale_update_object(gCurrentObject))return;',1)
    result[name]=s
    name='src/game/behaviors/breakable_box_small.inc.c';s=read(name)
    if 'INT_STATUS_STOP_RIDING' not in s:
        at='    if (sp1E & 2) {'
        if s.count(at)!=1:raise ValueError('Small box impact boundary')
        s=s.replace(at,'''    /* Match Smooth's explicit strike path as well as wall impacts. */
    u32 breakStatus = ATTACK_KICK_OR_TRIP | INT_STATUS_INTERACTED | INT_STATUS_WAS_ATTACKED | INT_STATUS_STOP_RIDING;
    if ((sp1E & 2) || (o->oInteractStatus & breakStatus) == breakStatus) {''',1)
    result[name]=s
    name='src/game/interaction.c';s=read(name)
    s=s.replace('    smb_host_bounce(m,velY);\n','').replace('struct MarioState;\nvoid smb_host_bounce(struct MarioState*,float);\n','')
    at='    m->vel[1] = velY;'
    if at not in s:raise ValueError('Original bounce velocity boundary')
    s='struct MarioState;\nvoid smb_host_bounce(struct MarioState*,float);\n'+s
    s=s.replace(at,at+'\n    smb_host_bounce(m,velY);',1);result[name]=s
    pole_signature='u32 interact_pole(struct MarioState *m, UNUSED u32 interactType, struct Object *o) {'
    s=s.replace('struct MarioState;\nstruct Object;\nint smb_host_pole_entry(struct MarioState*,struct Object*);\n','').replace('    if(smb_host_pole_entry(m,o)==1)return FALSE;\n','').replace(' || smb_host_pole_entry(m,o)==2','')
    if s.count(pole_signature)!=1:raise ValueError('Original pole interaction boundary')
    s='struct MarioState;\nstruct Object;\nint smb_host_pole_entry(struct MarioState*,struct Object*);\n'+s
    s=s.replace(pole_signature,pole_signature+'\n    if(smb_host_pole_entry(m,o)==1)return FALSE;',1)
    before='if (!(m->prevAction & ACT_FLAG_ON_POLE) || m->usedObj != o) {'
    if s.count(before)!=1:raise ValueError('Original same-pole guard boundary')
    s=s.replace(before,'if (!(m->prevAction & ACT_FLAG_ON_POLE) || m->usedObj != o || smb_host_pole_entry(m,o)==2) {',1);result[name]=s

    name='src/game/mario_actions_automatic.c';s=read(name)
    declaration='struct MarioState;\nint smb_host_pole_motion_owned(struct MarioState*);\n'
    if declaration not in s:
        turn='    m->faceAngle[1] = cameraAngle - approach_s32'
        if s.count(turn)!=1:raise ValueError('Pole camera heading boundary')
        s=s.replace(turn,turn.replace('    m->','    if (!smb_host_pole_motion_owned(m)) m->'),1)
        start=s.index('s32 act_climbing_pole(')
        position='    if (set_pole_position(m, 0.0f) == POLE_NONE) {'
        end=s.index(position,start)+len(position)
        s=declaration+s[:end]+'''
        if (smb_host_pole_motion_owned(m) && marioObj->oMarioPolePos >= m->usedObj->hitboxHeight - 100.4f) {
            return set_mario_action(m, ACT_HOLDING_POLE, 0);
        }'''+s[end:]
        s=s.replace('&& m->controller->stickY > 50.0f)', '&& (m->controller->stickY > 50.0f || smb_host_pole_motion_owned(m)))',1)
    result[name]=s
    name='src/game/behaviors/bobomb.inc.c';s=read(name)
    s=s.replace('    if(smb_host_held_bomb(o))return;\n','').replace('struct Object;\nint smb_host_held_bomb(struct Object*);\n','')
    signature='void bobomb_held_loop(void) {'
    if signature not in s:raise ValueError('Original held bomb boundary')
    s='struct Object;\nint smb_host_held_bomb(struct Object*);\n'+s.replace(signature,signature+'\n    if(smb_host_held_bomb(o))return;',1);result[name]=s

    name='src/game/mario_actions_airborne.c';s=read(name)
    s=s.replace('struct MarioState;\nint smb_host_carry_air(struct MarioState*);\n','').replace('    if(smb_host_carry_air(m))return;\n','')
    at='void update_air_without_turn(struct MarioState *m) {'
    if at not in s:raise ValueError('Original held-air steering boundary')
    s='struct MarioState;\nint smb_host_carry_air(struct MarioState*);\n'+s.replace(at,at+'\n    if(smb_host_carry_air(m))return;',1)
    declaration='float smb_host_wing_steer(struct MarioState*,float);\n'
    if declaration not in s:
        for axis,divisor in [('X','4.0f'),('Y','5.0f')]:
            old=f'm->controller->stick{axis} * (m->forwardVel / {divisor})'
            if s.count(old)!=1:raise ValueError('Wing Cap steering boundary')
            s=s.replace(old,f'm->controller->stick{axis} * (smb_host_wing_steer(m, m->forwardVel) / {divisor})',1)
        s='struct MarioState;\n'+declaration+s
    result[name]=s

    name='src/engine/surface_collision.c';s=read(name)
    filter_line='if (gCheckingSurfaceCollisionsForCamera && (list->surface->flags & SURFACE_FLAG_NO_CAM_COLLISION))'
    old_declaration='extern int smb_camera_solid_ray;\n'
    old_filter=filter_line[:-1]+''' &&
            !(smb_camera_solid_ray && list->surface->normal.y > -.5f && list->surface->normal.y < .5f &&
              list->surface->type != SURFACE_VANISH_CAP_WALLS))'''
    s=s.replace(old_declaration,'').replace(old_filter,filter_line)
    declaration='struct Surface;\nint smb_camera_include_hidden_wall(const struct Surface*);\n'
    if declaration not in s:
        if s.count(filter_line)!=1:raise ValueError('Final camera ray surface filter')
        s=s.replace(filter_line,filter_line[:-1]+' && !smb_camera_include_hidden_wall(list->surface))',1)
        s=declaration+s
    result[name]=s
    name='src/game/behaviors/whomp.inc.c';s=read(name)
    s=s.replace('struct Object;\nint smb_host_pound_pending(struct Object*);\n','').replace(' || smb_host_pound_pending(o)','')
    start=s.index('void whomp_on_ground(void)');prefix=s[:start];body=s[start:]
    candidates=['cur_obj_is_any_player_on_platform()','cur_obj_is_mario_on_platform()','gMarioObject->platform == o']
    at=next((a for a in candidates if 'if ('+a+')' in body),None)
    if not at:raise ValueError('Original prone Whomp platform boundary')
    body=body.replace('if ('+at+')','if ('+at+' || smb_host_pound_pending(o))',1)
    result[name]='struct Object;\nint smb_host_pound_pending(struct Object*);\n'+prefix+body
    name='actors/door/model.inc.c';s=read(name)
    start=s.index('const Gfx door_seg3_dl_030141C0[]');end=s.index('const Gfx door_seg3_dl_03014218[]',start)
    material=s[start:end].replace('G_CC_MODULATERGBA, G_CC_MODULATERGBA','G_CC_DECALRGBA, G_CC_DECALRGBA')
    if 'G_CC_DECALRGBA, G_CC_DECALRGBA' not in material:raise ValueError('Door gold label material boundary')
    result[name]=s[:start]+material+s[end:]
    name='actors/door/geo.inc.c';s=read(name)
    # Draw the label as a cutout before the translucent Wing Cap light. Use
    # the raised quad at both distances: the far decal was flush with the wood.
    for raised,flush in [('03014250','03014280'),('030142B0','030142E0'),('03014310','03014340')]:
        cutout=f'GEO_DISPLAY_LIST(LAYER_ALPHA, door_seg3_dl_{raised})'
        if s.count(cutout)==2:continue
        for layer,display_list in [('LAYER_TRANSPARENT',raised),('LAYER_TRANSPARENT_DECAL',flush)]:
            original=f'GEO_DISPLAY_LIST({layer}, door_seg3_dl_{display_list})'
            if s.count(original)!=1:raise ValueError(f'Castle door emblem boundary: {display_list}')
            s=s.replace(original,cutout)
    result[name]=s
    for name in ['src/game/mario_actions_airborne.c']:
        s=result[name]
        s=s.replace('struct MarioState;\nint smb_host_fall_landing(struct MarioState*);\n','').replace('    {int host=smb_host_fall_landing(m);if(host)return host==2;}\n','')
        for signature in ['s32 check_fall_damage(struct MarioState *m, u32 hardFallAction) {','s32 check_fall_damage_or_get_stuck(struct MarioState *m, u32 hardFallAction) {']:
            if s.count(signature)!=1:raise ValueError('Host fall-landing boundary')
            s=s.replace(signature,signature+'\n    {int host=smb_host_fall_landing(m);if(host)return host==2;}',1)
        result[name]='struct MarioState;\nint smb_host_fall_landing(struct MarioState*);\n'+s
    name='src/game/mario_step.c';s=read(name)
    declaration='struct MarioState;\nstruct Surface;\nstruct Surface* smb_host_carry_wall(struct MarioState*,const float*);\n'
    check='    struct Surface* sweptWall = smb_host_carry_wall(m, nextPos);\n    if (sweptWall) {\n        m->wall = sweptWall;\n        return GROUND_STEP_HIT_WALL_STOP_QSTEPS;\n    }\n\n'
    s=s.replace(declaration,'').replace(check,'')
    start=s.index('static s32 perform_ground_quarter_step(')
    at=s.index('    floorHeight = find_floor(nextPos[0],',start)
    result[name]=declaration+s[:at]+check+s[at:]
    name='src/game/behaviors/eyerok.inc.c';s=read(name)
    declaration=('struct Object;\nint smb_host_eyerok_active(void);\n'
                 'int smb_host_eyerok_eye_hit(struct Object*);\n')
    if declaration not in s:
        at='    if (o->oEyerokReceivedAttack != 0 && '
        start=s.index(at);end=s.index(') {',start)
        stock=s[start+8:end]
        s=s[:start]+f'    if (smb_host_eyerok_eye_hit(o) || ({stock})) {{'+s[end+3:]
        at='static void eyerok_hand_act_smash(void) {'
        start=s.index(at)+len(at)
        s=s[:start]+'''
    if (smb_host_eyerok_active() && o->oTimer > 66) {
        o->oForwardVel = o->oVelY = 0;
        o->oGravity = -4.0f;
        o->oAction = EYEROK_HAND_ACT_RETREAT;
        return;
    }'''+s[start:]
        at='static void eyerok_hand_act_fist_sweep(void) {'
        start=s.index(at)+len(at)
        s=s[:start]+'''
    if (smb_host_eyerok_active() && (o->oMoveFlags & OBJ_MOVE_HIT_WALL)) {
        o->oForwardVel = 0;
        o->oAction = EYEROK_HAND_ACT_RETREAT;
        return;
    }'''+s[start:]
        at='    if (o->oEyerokBossNumHands == 0) {'
        start=s.index(at)
        s=s[:start]+'''    /* The authored repeat slam applies pressure while the player stays
     * close. End the sequence after its current pound so the eye can open. */
    if (smb_host_eyerok_active() && o->oEyerokBossUnk104 < 0 &&
        o->oEyerokBossActiveHand == 0 && ++o->oEyerokBossUnk104 == 0) {
        o->oEyerokBossUnk104 = 1;
    }
'''+s[start:]
        s=declaration+s
    result[name]=s
    return result
