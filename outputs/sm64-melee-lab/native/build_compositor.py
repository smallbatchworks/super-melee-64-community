"""Private Aurora patches: render C + T so final RGB = C + world * T.

An alpha-only target cannot carry Melee's additive/subtractive/multiply effects.
C uses signed half floats; T uses the native destination blend factor. Both
attachments are produced by the same draw, with the same depth/alpha tests.
Only this lab's copied libraries are rebuilt.
"""
from pathlib import Path
import os,sys,shutil
import json,subprocess
HERE=Path(__file__).resolve().parent
ROOT=HERE.parents[2]; OUT=Path(os.environ.get('SMB_RUNTIME_DIR',str(ROOT/'work/melee-embedded'))); ABI=OUT/'abi/aurora-lib'

def device_synchronization_source(source):
    # Keep WebGPU API validation and shader bounds robustness in release builds.
    # The embedded compositor adds compute/readback commands to Aurora's device.
    source=source.replace('        "skip_validation",\n','').replace('        "disable_robustness",\n','')
    if 'SMB_DEVICE_SYNCHRONIZATION' in source:return source
    at='      const auto feature = supportedFeatures.features[i];'
    if source.count(at)!=1:raise ValueError('Native Dawn supported-feature boundary')
    source=source.replace('    std::vector<wgpu::FeatureName> requiredFeatures;', '    g_smbDeviceSynchronizationRequested=false;\n    std::vector<wgpu::FeatureName> requiredFeatures;',1)
    namespace='namespace aurora::webgpu {'
    if source.count(namespace)!=1:raise ValueError('Native Dawn device namespace boundary')
    source=source.replace(namespace,namespace+'\n// Set only when the required feature is passed to successful device creation.\nbool g_smbDeviceSynchronizationRequested=false;',1)
    source=source.replace(at,at+"\n      // SMB_DEVICE_SYNCHRONIZATION: frame worker and region readback share a device.\n      if(feature==wgpu::FeatureName::ImplicitDeviceSynchronization){\n        requiredFeatures.push_back(feature);g_smbDeviceSynchronizationRequested=true;\n        continue;\n      }",1)
    return source

def refraction_shader_source(source):
    """Export retail cloak's final, normal-map-distorted screen coordinates."""
    if 'std::string smbRefractionUV;' in source:return source
    marker='  for (int i = 0; i < config.tevStageCount; ++i) {\n    const auto& stage = config.tevStages[i];\n    const bool needsIndirectCoord'
    assert source.count(marker)==1
    source=source.replace(marker,'  std::string smbRefractionUV;\n'+marker)
    marker='    // EFB copies (including projected fighter shadows)'
    source=source.replace(marker,'''    if (i == 0 && config.tevStageCount == 1 && config.numIndStages == 1 &&
        stage.texMapId == GX_TEXMAP1 && stage.texCoordId == GX_TEXCOORD1 &&
        stage.indTexMtxId == GX_ITM_0) smbRefractionUV = uvIn;
'''+marker)
    marker='      fragReturn += "\\n    out_frag.normal = prev;";'
    assert source.count(marker)==1
    source=source.replace(marker,marker+'''
      if (!smbRefractionUV.empty())
        fragReturn += fmt::format("\\n    out_frag.color = vec4f({}, 0.0, -1.0);", smbRefractionUV);
''')
    return source

def refraction_pipeline_source(source):
    if '// SMB retail refraction coordinates' in source:return source
    marker='  colorTargets[gfx::SceneColorAttachmentIndex].writeMask = to_write_mask(options.colorUpdate, options.alphaUpdate);'
    assert source.count(marker)==1
    return source.replace(marker,marker+'''
  // SMB retail refraction coordinates use a signed marker in unused C alpha.
  const auto& sc = config.shaderConfig;
  if (layout.colorAttachmentCount == 2 && options.colorUpdate && sc.tevStageCount == 1 &&
      sc.numIndStages == 1 && sc.tevStages[0].texMapId == GX_TEXMAP1 &&
      sc.tevStages[0].texCoordId == GX_TEXCOORD1 && sc.tevStages[0].indTexMtxId == GX_ITM_0)
    colorTargets[gfx::SceneColorAttachmentIndex].writeMask = wgpu::ColorWriteMask::All;
''')
def build():
    plan=json.loads((OUT/'cached-build-plan.json').read_text())
    def compile(relative,source,library):
        path=OUT/'compositor'/relative;path.parent.mkdir(parents=True,exist_ok=True);path.write_text(source)
        obj=path.with_name(path.name+('.obj' if plan.get('target')=='windows' else '.o'))
        subprocess.run(plan['gpu_compiler']+['-I',str((ABI/relative).parent),'-c',str(path),'-o',str(obj)],check=True)
        subprocess.run([plan.get('archiver','ar'),'r',str(OUT/'pinned-link-inputs/extern/aurora'/library),str(obj)],check=True)
    s=(ABI/'window.cpp').read_text()
    s=s.replace('void show_window() {','void show_window() {\n  if(SDL_getenv("SM64_MELEE_LIBRARY")){Log.info("SMB donor window hidden from creation");return;}')
    s=s.replace('bool is_paused() noexcept {','bool is_paused() noexcept {\n  if(SDL_getenv("SM64_MELEE_LIBRARY"))return false;')
    s=s.replace('if ((flags & (SDL_WINDOW_MINIMIZED | SDL_WINDOW_HIDDEN)) != 0u) {',
        'if (!SDL_getenv("SM64_MELEE_LIBRARY") && (flags & (SDL_WINDOW_MINIMIZED | SDL_WINDOW_HIDDEN)) != 0u) {')
    compile('window.cpp',s,'libaurora_core.a')
    s=(ABI/'gfx/recording.cpp').read_text()
    s=s.replace('void end_color_pass() {', '''// Called only for the embedded fighter pass. No public struct/ABI changes.
void smb_transmittance_target(wgpu::TextureView view) {
  auto& pass=current_render_passes()[g_recorder.currentRenderPass];
  auto& target=pass.colorAttachments[1];
  target.semantic=ColorAttachmentSemantic::Normal;
  target.format=wgpu::TextureFormat::RGBA8Unorm;
  target.size=pass.colorAttachments[0].size;target.view=std::move(view);
  target.clearValue={1.f,1.f,1.f,1.f};target.loadOp=wgpu::LoadOp::Clear;
  target.storeOp=wgpu::StoreOp::Store;target.clear=true;
  pass.colorAttachmentCount=2;
}
void end_color_pass() {''')
    compile('gfx/recording.cpp',s,'libaurora_gx.a')
    # Record the actual draw owner in the spare immediate word. Process tags
    # in FIFO order so the threaded renderer cannot read next frame's owner.
    s=(ABI/'gx/command_processor.cpp').read_text()
    s=s.replace('static uint32_t sMarkerTag = 0;', 'static uint32_t sMarkerTag = 0, smbSeat = 0;')
    s=s.replace('    sMarkerTag = static_cast', """    if (label.size()==5 && label.compare(0,4,"SMB:")==0) {
      smbSeat=static_cast<u32>(label[4]-'0'); return;
    }
    sMarkerTag = static_cast""")
    s=s.replace('  immediates.fogRangeBase =', """  immediates._pad = state.blendMode==GX_BM_BLEND && state.blendFacDst!=GX_BL_ZERO ? 255u : smbSeat;
  immediates.fogRangeBase =""")
    s=s.replace('lastDraw != nullptr && lastDraw->instanceCount', 'lastDraw != nullptr && (lastDraw->immediateData._pad==255u || lastDraw->immediateData._pad==smbSeat) && lastDraw->instanceCount')
    compile('gx/command_processor.cpp',s,'libaurora_gx.a')
    s=(ABI/'gx/shader.cpp').read_text()
    # Native normals are unused in this pass; location 1 carries the unmodified
    # TEV output, including its real texture/vertex alpha, for T's blend factor.
    begin=s.index('    if (wantNormal) {\n      if (useNormalTarget)')
    end=s.index('    if (wantZTex) {',begin)
    s=s[:begin]+'''    if (wantNormal) {
      fragReturn += "\\n    out_frag.normal = prev;";
    }
'''+s[end:]
    s=refraction_shader_source(s).replace('out_frag.normal = prev;', 'out_frag.normal = vec4f(prev.rgb,select(f32(imm._pad)/255.0,prev.a,imm._pad==255u));')
    # Particle depth must not move a hidden fighter in front of terrain.
    s=s.replace('out_frag.color = prev;', 'out_frag.color = prev; if (imm._pad >= 1u && imm._pad <= 8u) { out_frag.color.a = in.pos.z; }')
    compile('gx/shader.cpp',s,'libaurora_gx.a')
    compile('webgpu/gpu.cpp',device_synchronization_source((ABI/'webgpu/gpu.cpp').read_text()),'libaurora_core.a')
    s=(ABI/'gx/pipeline.cpp').read_text()
    s=s.replace('if (config.alphaUpdate && config.dstAlpha != UINT32_MAX && config.dstAlpha != 0) {',
      'if (layout.colorAttachmentCount == 1 && config.alphaUpdate && config.dstAlpha != UINT32_MAX && config.dstAlpha != 0) {')
    compile('gx/pipeline.cpp',s,'libaurora_gx.a')
    s=(ABI/'gx/gx.cpp').read_text()
    needle='  colorTargets[gfx::SceneColorAttachmentIndex].blend = &blendState;'
    s=s.replace(needle,'''  // Preserve native RGB operations. T starts white, and each draw scales it
  // by exactly the factor with which that draw retains its background.
  wgpu::BlendState trans{};
  trans.color.operation=wgpu::BlendOperation::Add;
  trans.color.srcFactor=wgpu::BlendFactor::Zero;
  auto retain=wgpu::BlendFactor::Zero;
  if(config.blendMode==GX_BM_BLEND) {
    retain=to_blend_factor(config.blendFacDst,true);
    if(config.blendFacSrc==GX_BL_DSTCLR && config.blendFacDst==GX_BL_ZERO)
      retain=wgpu::BlendFactor::Src;
  } else if(config.blendMode==GX_BM_SUBTRACT ||
            (config.blendMode==GX_BM_LOGIC && config.blendOp==GX_LO_NOOP))
    retain=wgpu::BlendFactor::One;
  trans.color.dstFactor=retain;
  // Use T.a only for solid silhouettes. Preserve T.rgb and all source
  // alpha blend factors on translucent particles, shadows and overlays.
  trans.alpha.srcFactor=retain==wgpu::BlendFactor::Zero?wgpu::BlendFactor::One:wgpu::BlendFactor::Zero;
  trans.alpha.dstFactor=retain==wgpu::BlendFactor::Zero?wgpu::BlendFactor::Zero:wgpu::BlendFactor::One;
  if(layout.colorAttachmentCount==2) {
    colorTargets[1].blend=&trans;
    colorTargets[1].writeMask=options.colorUpdate?wgpu::ColorWriteMask::All:wgpu::ColorWriteMask::None;
  }
'''+needle)
    s=refraction_pipeline_source(s)
    mask='  colorTargets[gfx::SceneColorAttachmentIndex].writeMask = to_write_mask(options.colorUpdate, options.alphaUpdate);'
    assert mask in s
    s=s.replace(mask,mask+"""
  // Preserve the fighter depth on blended draws. The cloak override below
  // still needs all four channels for its signed refraction marker.
  if(layout.colorAttachmentCount==2 && options.colorUpdate && retain!=wgpu::BlendFactor::Zero)
    colorTargets[gfx::SceneColorAttachmentIndex].writeMask=wgpu::ColorWriteMask::Red | wgpu::ColorWriteMask::Green | wgpu::ColorWriteMask::Blue;
""")
    compile('gx/gx.cpp',s,'libaurora_gx.a')
if __name__=='__main__':build()
