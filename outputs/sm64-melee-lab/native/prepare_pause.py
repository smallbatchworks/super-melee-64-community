"""Bind the adventure pause controls to the existing SM64 pause and warp."""
def pause_sources(read):
    paths=('src/game/level_update.c','src/game/camera.c','src/game/ingame_menu.c','src/game/hud.c',
           'src/game/rendering_graph_node.c','src/game/behaviors/bowser.inc.c',
           'src/game/behaviors/tuxie.inc.c')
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
    level=replace(level,'s32 play_mode_paused(void) {',
        '''s32 play_mode_paused(void) {
    if (gPauseScreenMode == 0) {
        int pause = smb_host_pause_input();
        if (pause == SMB_PAUSE_MELEE) return 0;
        if (pause == SMB_PAUSE_RESUME || pause == SMB_PAUSE_QUIT) {
            gCameraMovementFlags &= ~CAM_MOVE_PAUSE_SCREEN;
            if (pause == SMB_PAUSE_QUIT) level_trigger_warp(&gMarioStates[0], WARP_OP_STAR_EXIT);
            set_play_mode(PLAY_MODE_NORMAL);
            return 0;
        }
    }''')
    edited[paths[0]]=level if level.startswith(header) else header+level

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
    return edited
