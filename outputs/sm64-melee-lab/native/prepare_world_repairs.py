def world_repair_sources(read):
    result={}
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
