"""Bind the adventure pause controls to the existing SM64 pause and warp."""
def pause_sources(read):
    paths=('src/game/level_update.c','src/game/camera.c','src/game/ingame_menu.c','src/game/hud.c',
           'src/game/rendering_graph_node.c','src/game/behaviors/bowser.inc.c',
           'src/game/behaviors/tuxie.inc.c','src/game/mario_actions_cutscene.c')
    edited={name:read(name) for name in paths}

    def replace(source,before,after):
        if after in source:return source
        if source.count(before)!=1:raise ValueError(f'Pause control boundary {before!r}')
        return source.replace(before,after,1)

    header='#include "pc/sm64_pause.h"\n'
    level=edited[paths[0]]
    level=replace(level,'lower_background_noise(1);',
                  'if (!smb_host_pause_begin()) lower_background_noise(1);')
    # Older staged hosts already have this branch from the initial integration.
    level=level.replace('if (pause == SMB_PAUSE_RESUME || pause == SMB_PAUSE_QUIT) {\n            raise_background_noise(1);',
                        'if (pause == SMB_PAUSE_RESUME || pause == SMB_PAUSE_QUIT) {')
    level=replace(level,'void set_play_mode(s16 playMode) {',
        '''void set_play_mode(s16 playMode) {
    if (playMode != PLAY_MODE_PAUSED) smb_host_pause_end();''')
    level=level.replace(
        'if (pause == SMB_PAUSE_QUIT) level_trigger_warp(&gMarioStates[0], WARP_OP_STAR_EXIT);',
        '''if (pause == SMB_PAUSE_QUIT) {
                level_trigger_warp(&gMarioStates[0], WARP_OP_STAR_EXIT);
                if (sDelayedWarpOp == WARP_OP_STAR_EXIT) sDelayedWarpArg = SMB_PAUSE_RETURN_ARG;
            }''')
    level=replace(level,'s32 play_mode_paused(void) {',
        '''s32 play_mode_paused(void) {
    if (gPauseScreenMode == 0) {
        int pause = smb_host_pause_input();
        if (pause == SMB_PAUSE_MELEE) return 0;
        if (pause == SMB_PAUSE_RESUME || pause == SMB_PAUSE_QUIT) {
            gCameraMovementFlags &= ~CAM_MOVE_PAUSE_SCREEN;
            if (pause == SMB_PAUSE_QUIT) {
                level_trigger_warp(&gMarioStates[0], WARP_OP_STAR_EXIT);
                if (sDelayedWarpOp == WARP_OP_STAR_EXIT) sDelayedWarpArg = SMB_PAUSE_RETURN_ARG;
            }
            set_play_mode(PLAY_MODE_NORMAL);
            return 0;
        }
    }''')
    for action in ('ACT_EXIT_AIRBORNE','ACT_FALLING_EXIT_AIRBORNE','ACT_SPECIAL_EXIT_AIRBORNE'):
        level=replace(level,f'set_mario_action(m, {action}, 0);',
                      f'set_mario_action(m, {action}, actionArg == SMB_PAUSE_RETURN_ARG ? actionArg : 0);')
    edited[paths[0]]=level if level.startswith(header) else header+level

    # Use the course's authentic exit trajectory and landing, then resume play
    # before the results screen reads the previous completed course.
    cutscene=edited[paths[7]]
    landing='if (airStepLanded) {\n        set_mario_action(m, endAction, 0);'
    cutscene=replace(cutscene,landing,'''if (airStepLanded) {
        set_mario_action(m, endAction,
                         endAction == ACT_EXIT_LAND_SAVE_DIALOG && m->actionArg == SMB_PAUSE_RETURN_ARG
                             ? SMB_PAUSE_RETURN_ARG : 0);''')
    render='set_menu_mode(RENDER_COURSE_DONE_SCREEN);'
    start=cutscene.index('s32 act_exit_land_save_dialog(')
    tail=cutscene[start:]
    if 'm->actionArg == SMB_PAUSE_RETURN_ARG' not in tail:
        # Insert before the time stop and results menu, inside the animation gate.
        stop='if (gLastCompletedCourseNum != COURSE_BITDW'
        at=tail.index(stop)
        tail=tail[:at]+'''if (m->actionArg == SMB_PAUSE_RETURN_ARG) {
                    m->faceAngle[1] += 0x8000;
                    return set_mario_action(m, ACT_IDLE, 0);
                }
                '''+tail[at:]
        if render not in tail:raise ValueError('Missing course results screen')
        cutscene=cutscene[:start]+tail
    cutscene=cutscene.replace('m->actionArg == 0 ? MARIO_ANIM_GENERAL_LAND','(m->actionArg == 0 || m->actionArg == SMB_PAUSE_RETURN_ARG) ? MARIO_ANIM_GENERAL_LAND')
    cutscene=cutscene.replace('m->actionArg == 0 ? CHAR_ANIM_GENERAL_LAND','(m->actionArg == 0 || m->actionArg == SMB_PAUSE_RETURN_ARG) ? CHAR_ANIM_GENERAL_LAND')
    edited[paths[7]]=cutscene if cutscene.startswith(header) else header+cutscene

    edited[paths[1]]=edited[paths[1]].replace('\n            smb_host_pause_view(gc->pos, gc->focus);','')
    renderer=edited[paths[4]]
    roll='    mtxf_rotate_xy(rollMtx->m, node->rollScreen);\n\n    gSPMatrix'
    sample='        mtxf_lookat(camInterp.m, posInterp, focusInterp, sCameraNode->roll);'
    if sample in renderer:
        renderer=renderer.replace('''    if (smb_host_pause_view(node->pos, node->focus)) {
        vec3f_copy(node->prevPos, node->pos);
        vec3f_copy(node->prevFocus, node->focus);
    }
''','')
        renderer=replace(renderer,roll,'    bool meleePause = smb_host_pause_view(node->pos, node->focus);\n'+roll)
        previous='    if (gGlobalTimer == node->prevTimestamp + 1 && gGlobalTimer != gLakituState.skipCameraInterpolationTimestamp) {\n        mtxf_lookat(cameraTransform, node->prevPos, node->prevFocus, node->roll);'
        renderer=replace(renderer,previous,'''    if (meleePause) smb_host_pause_previous(node->prevPos, node->prevFocus);
    if (meleePause || (gGlobalTimer == node->prevTimestamp + 1 && gGlobalTimer != gLakituState.skipCameraInterpolationTimestamp)) {
        mtxf_lookat(cameraTransform, node->prevPos, node->prevFocus, node->roll);''')
        renderer=replace(renderer,sample,
                         '        smb_host_pause_capture(posInterp, focusInterp);\n'+sample)
    else:
        roll=roll.replace('rollMtx->m','rollMtx')
        renderer=replace(renderer,roll,'    smb_host_pause_view(node->pos, node->focus);\n'+roll)
    # Dynamic arena floors can follow the player in the opaque list. Queue
    # the boundary and fighters together after those floors in both hosts.
    for mesh,space in (('meleeMesh',''),('fighterMesh',' ')):
        before=f'geo_append_display_list({mesh},{space}LAYER_OPAQUE);'
        if before in renderer:
            renderer=replace(renderer,before,
                f'extern int smb_host_fighter_layer(void);\n                geo_append_display_list({mesh}, smb_host_fighter_layer());')
    edited[paths[4]]=renderer if renderer.startswith(header) else header+renderer

    bowser=edited[paths[5]]
    eyes='Gfx *geo_switch_bowser_eyes(s32 run, struct GraphNode *node, UNUSED Mat4 *mtx) {'
    bowser=replace(bowser,eyes,eyes+'\n    if (smb_host_pause_overlay()) return NULL;')
    edited[paths[5]]=bowser if bowser.startswith(header) else header+bowser

    # Unlike Peach and Mario, the mother penguin originally read the render
    # clock. Use the world update clock so her blink follows the simulation.
    edited[paths[6]]=replace(edited[paths[6]],'timer = gGlobalTimer % 50;',
                             'timer = gAreaUpdateCounter % 50;')

    menu=edited[paths[2]]
    before='s16 render_menus_and_dialogs(void) {' if 's16 render_menus_and_dialogs(void) {' in menu else 's16 render_menus_and_dialogs() {'
    menu=replace(menu,before,before+'\n    if (smb_host_pause_overlay()) return 0;')
    edited[paths[2]]=menu if menu.startswith(header) else header+menu
    hud=edited[paths[3]]
    hud=replace(hud,'void render_hud(void) {',
        '''void render_hud(void) {
    if (smb_host_pause_overlay()) {
        Gfx* pause = gDisplayListHead++;
        pause->words.w0 = 0xC3000000;
        pause->words.w1 = 0;
        return;
    }''')
    edited[paths[3]]=hud if hud.startswith(header) else header+hud
    # A room switch normally displays only Mario's room. In a local
    # match emit each occupied local room once for split-view replay.
    path='src/game/rendering_graph_node.c'
    if 'smb_royale_room_mask' not in edited[path]:
        marker='    if (selectedChild != NULL) {\n        geo_process_node_and_siblings(selectedChild);'
        edited[path]=replace(edited[path],marker,"""    extern unsigned long long smb_royale_room_mask(void);
    if (node->fnNode.func == geo_switch_area && node->fnNode.node.children) {
        unsigned long long mask = smb_royale_room_mask();
        if (mask) {
            struct GraphNode *child = node->fnNode.node.children;
            do {
                if (mask & 1) geo_process_node_and_siblings(child);
                child = child->next;
                mask >>= 1;
            } while (mask && child && child != node->fnNode.node.children);
            return;
        }
    }
""" + marker)
        edited[path]=edited[path].replace('#include "rendering_graph_node.h"','#include "rendering_graph_node.h"\n#include "object_helpers.h"',1)
    interaction='src/game/interaction.c'
    star='u32 interact_star_or_key(struct MarioState *m, UNUSED u32 interactType, struct Object *o) {'
    edited[interaction]=replace(read(interaction),star,star+"""
    extern int smb_royale_no_course_stars(void);
    if (smb_royale_no_course_stars()) return 0;""")
    coin='u32 interact_coin(struct MarioState *m, UNUSED u32 interactType, struct Object *o) {'
    edited[interaction]=replace(edited[interaction],coin,coin+"""
    extern int smb_royale_coin_owner(void);
    if (smb_royale_coin_owner()) return 0;""")
    cap='u32 interact_cap(struct MarioState *m, UNUSED u32 interactType, struct Object *o) {'
    edited[interaction]=replace(edited[interaction],cap,cap+"""
    extern int smb_royale_owns_caps(void);
    if (smb_royale_owns_caps() && (get_mario_cap_flag(o) & (MARIO_METAL_CAP | MARIO_VANISH_CAP))) return 0;""")
    one='src/game/behaviors/mushroom_1up.inc.c'
    entry='void bhv_1up_interact(void) {'
    edited[one]=replace(read(one),entry,entry+"""
    extern int smb_royale_mushroom(struct Object*);
    if (smb_royale_mushroom(o)) return;""")
    return edited


def local_views(source):
    """Replay one world display list per camera, without extra simulation ticks."""
    rotate="""    extern void smb_local_rotate(float*,const float*);
    float rotated[4][4];
    smb_local_rotate(&rotated[0][0], &rsp.modelview_matrix_stack[rsp.modelview_matrix_stack_size-1][0][0]);
    gfx_matrix_mul(rsp.MP_matrix,rotated,rsp.P_matrix);
"""
    if 'mtxf_mul(rsp.MP_matrix,' in source:
        rotate=rotate.replace('gfx_matrix_mul(', 'mtxf_mul(')
    if 'smb_local_view(' in source:
        if 'smb_local_rotate(' in source:return source
        guard='    if(!smb_multi||rsp.P_matrix[3][3]>.5f)return;'
        if source.count(guard)!=1:raise ValueError('Split camera upgrade boundary')
        return source.replace(guard,guard+'\n'+rotate)
    hook=source.index('static void ',source.rindex('\n',0,source.index('gfx_sp_matrix(')))
    source=source[:hook]+"""
extern int smb_local_view(int, int, int, int*,float*);
static int smb_rect[4],smb_multi;
static float smb_eye_offset[3];
static void smb_adjust_view(void){
    if(!smb_multi||rsp.P_matrix[3][3]>.5f)return;
"""+rotate+"""    for(int j=0;j<4;j++){
        for(int k=0;k<3;k++)rsp.MP_matrix[3][j]+=smb_eye_offset[k]*rsp.P_matrix[k][j];
    }
    if(smb_rect[2]==gfx_current_dimensions.width)
        for(int k=0;k<4;k++)rsp.MP_matrix[k][0]*=.5f;
}
""" +source[hook:]
    anchor='rsp.modelview_matrix_stack[rsp.modelview_matrix_stack_size - 1], rsp.P_matrix);'
    if source.count(anchor)!=2:raise ValueError('World matrix boundary')
    source=source.replace(anchor,anchor+' smb_adjust_view();')
    for field in ('viewport','scissor'):
        i=source.index('gfx_rapi->set_'+field+'(rdp.'+field)
        j=source.index(';',i)+1
        source=source[:i]+'if(smb_multi)gfx_rapi->set_'+field+'(smb_rect[0],smb_rect[1],smb_rect[2],smb_rect[3]);else '+source[i:j]+source[j:]
    reset='sHasInverseCameraMatrix=false;' if 'sHasInverseCameraMatrix' in source else ''
    anchor='    gfx_run_dl(commands);'
    if source.count(anchor)!=1:raise ValueError('World replay boundary')
    return source.replace(anchor,"""    int views=smb_local_view(0,gfx_current_dimensions.width,gfx_current_dimensions.height,smb_rect,smb_eye_offset);
    if(views<=1){
        gfx_run_dl(commands);
    }else{
        smb_multi=1;
        for(int i=0;i<views;i++){
            if(i){
                gfx_sp_reset();
                """+reset+"""
                smb_local_view(i,gfx_current_dimensions.width,gfx_current_dimensions.height,smb_rect,smb_eye_offset);
            }
            gfx_rapi->set_viewport(smb_rect[0],smb_rect[1],smb_rect[2],smb_rect[3]);
            gfx_rapi->set_scissor(smb_rect[0],smb_rect[1],smb_rect[2],smb_rect[3]);
            gfx_run_dl(commands);
            gfx_flush();
        }
        smb_multi=0;
        gfx_rapi->set_viewport(0,0,gfx_current_dimensions.width,gfx_current_dimensions.height);
        gfx_rapi->set_scissor(0,0,gfx_current_dimensions.width,gfx_current_dimensions.height);
        rendering_state.viewport.width=rendering_state.scissor.width=0;
        rdp.viewport_or_scissor_changed=true;
    }""")
