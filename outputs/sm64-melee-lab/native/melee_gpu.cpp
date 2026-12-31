/* Private native GX/HSD renderer into color + depth, with no donor world. */
#include "bridge_protocol.h"
#include "gfx/frame.hpp"
#include "gfx/recording.hpp"
#include "gx/fifo.hpp"
#include "gx/gx.hpp"
#include "gx/texture.hpp"
#include "webgpu/gpu.hpp"
#include <aurora/gfx.h>
namespace aurora::webgpu {extern bool g_smbDeviceSynchronizationRequested;}
#include <mutex>
#include <condition_variable>
#include <chrono>
#include <cstring>
#include <cstdio>
#include <cstdlib>
#include <algorithm>
#include <vector>
#include <array>
#include "smb_half_convert.h"
using namespace aurora;
namespace {
wgpu::Texture color,depth,transmittance;
wgpu::Buffer readback;
unsigned width,height,pitch,colorPitch;
std::mutex mutex;
std::condition_variable condition;
bool mapped,failed;
struct TargetBank {wgpu::Texture color,depth,transmittance;wgpu::Buffer readback;unsigned width=0,height=0,pitch=0,colorPitch=0;};
TargetBank target_banks[2];
unsigned desired_bank;
int half_output;
bool mapped_frame_ready;
#include "smb_gpu_region.inc"
void allocate(unsigned w,unsigned h) {
 auto& bank=target_banks[desired_bank];
 color=bank.color;depth=bank.depth;transmittance=bank.transmittance;readback=bank.readback;
 width=bank.width;height=bank.height;pitch=bank.pitch;colorPitch=bank.colorPitch;
 if(width==w&&height==h)return;
 gfx::gpu_synchronize();width=w;height=h;pitch=(w*4+255)&~255u;colorPitch=(w*8+255)&~255u;
 wgpu::TextureDescriptor desc{};desc.label="SM64 native Melee color";desc.size={w,h,1};
 desc.format=wgpu::TextureFormat::RGBA16Float;
 desc.usage=wgpu::TextureUsage::RenderAttachment|wgpu::TextureUsage::CopySrc|wgpu::TextureUsage::TextureBinding;
 color=webgpu::g_device.CreateTexture(&desc);
 desc.label="SM64 Melee transmittance";desc.format=wgpu::TextureFormat::RGBA8Unorm;
 transmittance=webgpu::g_device.CreateTexture(&desc);
 desc.label="SM64 native Melee depth";desc.format=wgpu::TextureFormat::Depth32Float;
 depth=webgpu::g_device.CreateTexture(&desc);
 /* The sparse transfer normally needs only a fraction of a full frame.
    Leave the full fallback buffer unallocated until it is actually used. */
 readback=nullptr;
 bank={color,depth,transmittance,readback,width,height,pitch,colorPitch};
}
}
extern "C" void smb_gpu_target_bank(unsigned bank){desired_bank=bank?1:0;}
extern "C" void smb_gpu_half_output(int mode){half_output=mode;}
extern "C" int smb_gpu_mapped_frame(SmbMappedFrame* frame) {
 if(!mapped_frame_ready||!frame||frame->size!=sizeof(*frame))return -1;
 const auto* data=static_cast<const unsigned char*>(readback.GetConstMappedRange());
 if(!data)return -1;
 *frame={sizeof(*frame),SMB_MAGIC,width,height,colorPitch,pitch,data,
         reinterpret_cast<const float*>(data+uint64_t(colorPitch)*height),data+uint64_t(colorPitch+pitch)*height};
 return 0;
}
extern "C" void smb_gpu_release_mapped(void) {
 if(mapped_frame_ready){mapped_source.Unmap();mapped_frame_ready=region_frame_ready=false;mapped_source=nullptr;}
}
extern "C" int smb_gpu_region_frame(SmbRegionFrame* frame) {
 if(!region_frame_ready||!frame||frame->size!=sizeof(*frame))return -1;
 const auto* data=static_cast<const unsigned char*>(mapped_source.GetConstMappedRange(0,region_mapped_bytes));if(!data)return -1;
 *frame={sizeof(*frame),SMB_MAGIC,region_width,region_height,region_color_pitch,region_plane_pitch,data,
 reinterpret_cast<const float*>(data+uint64_t(region_color_pitch)*region_height),data+uint64_t(region_color_pitch+region_plane_pitch)*region_height,width,height,region_x,region_y,region_tile_size,(uint32_t)region_tiles.size(),region_tile_columns,region_tiles.data()};return 0;
}
namespace aurora::gfx {void smb_transmittance_target(wgpu::TextureView);}
// Keep region mode selection in the renderer that implements it. Linking
// an older renderer must fail rather than copy a full frame into placeholders.
extern "C" void smb_gpu_begin_region_output(int rim){half_output=rim?4:3;}
extern "C" int smb_gpu_begin(unsigned w,unsigned h) {
 bool synchronized=webgpu::g_device&&webgpu::g_smbDeviceSynchronizationRequested;
 static bool checked=false;if(!checked){
  fprintf(stderr,"SMB GPU DEVICE synchronization=%d\n",synchronized);
  checked=true;
 }
 if(!synchronized)return -8;
 if(mapped_frame_ready)return -1;
 allocate(w,h);
 if(!gfx::begin_frame())return -1;
 gx::fifo::begin_frame();
 gfx::ColorPassDescriptor pass{};pass.label="Native fighters and projectiles";
 pass.colorView=color.CreateView();pass.colorFormat=wgpu::TextureFormat::RGBA16Float;
 pass.depthStencilView=depth.CreateView();pass.depthStencilFormat=wgpu::TextureFormat::Depth32Float;
 pass.targetSize={w,h,1};pass.hasDepth=true;pass.depthLoadOp=wgpu::LoadOp::Clear;
 pass.depthStoreOp=wgpu::StoreOp::Store;pass.depthClearValue=0;
 gfx::begin_color_pass(pass);gfx::smb_transmittance_target(transmittance.CreateView());
 return 0;
}
extern "C" int smb_gpu_end(float* rgba,float* depths,unsigned char* transmission) {
 const auto timing_begin=std::chrono::steady_clock::now();
 gx::fifo::drain();gx::fifo::end_frame();gx::texture::end_frame();
 static bool once=true;if(once){once=false;
  const float* p=reinterpret_cast<const float*>(&gx::g_gxState.pnMtx[0].pos);
  fprintf(stderr,"SMB GPU MATRIX %.3f %.3f %.3f %.3f | %.3f %.3f %.3f %.3f | %.3f %.3f %.3f %.3f\n",p[0],p[1],p[2],p[3],p[4],p[5],p[6],p[7],p[8],p[9],p[10],p[11]);
 }
 static bool warmed=false;if(!warmed){aurora_wait_pipelines(5000);warmed=true;}
 gfx::end_color_pass();gfx::finish();
 const auto timing_submit=std::chrono::steady_clock::now();
 {std::lock_guard lock(mutex);mapped=false;failed=false;}
 const bool region=half_output==3||half_output==4;
 if(region)region_initialize();
 else if(!readback) {
  wgpu::BufferDescriptor buffer{};
  buffer.label="SM64 Melee full frame transfer";
  buffer.size=uint64_t(colorPitch+pitch*2)*height;
  buffer.usage=wgpu::BufferUsage::CopyDst|wgpu::BufferUsage::MapRead;
  readback=webgpu::g_device.CreateBuffer(&buffer);
  target_banks[desired_bank].readback=readback;
 }
 gfx::end_frame([region](wgpu::CommandEncoder& encoder,std::vector<gfx::AfterSubmitCallback> callbacks) {
  if(region)region_find(encoder);
  else {
  wgpu::TexelCopyTextureInfo src{};src.texture=color;
  wgpu::TexelCopyBufferInfo dst{};dst.buffer=readback;dst.layout.bytesPerRow=colorPitch;dst.layout.rowsPerImage=height;
  wgpu::Extent3D size{width,height,1};encoder.CopyTextureToBuffer(&src,&dst,&size);
  src.texture=depth;src.aspect=wgpu::TextureAspect::DepthOnly;dst.layout.bytesPerRow=pitch;dst.layout.offset=uint64_t(colorPitch)*height;
  encoder.CopyTextureToBuffer(&src,&dst,&size);
  src.texture=transmittance;src.aspect=wgpu::TextureAspect::All;dst.layout.offset=uint64_t(colorPitch+pitch)*height;
  encoder.CopyTextureToBuffer(&src,&dst,&size);
  }
  auto command=encoder.Finish();webgpu::g_queue.Submit(1,&command);
  for(auto& callback:callbacks)callback();
  gfx::after_submit();
  auto mapping=(region?region_bounds_readback:readback).MapAsync(wgpu::MapMode::Read,0,region?region_bounds_bytes:uint64_t(colorPitch+pitch*2)*height,
#ifdef _WIN32
   wgpu::CallbackMode::WaitAnyOnly,
#else
   wgpu::CallbackMode::AllowSpontaneous,
#endif
   [](wgpu::MapAsyncStatus status,wgpu::StringView) {
    {std::lock_guard lock(mutex);failed=status!=wgpu::MapAsyncStatus::Success;mapped=true;}
    condition.notify_one();
   });
#ifdef _WIN32
  // TimedWaitAny is already required by the pinned Aurora instance. Wait for
  // this exact GPU operation on the render worker instead of timer polling.
  if(webgpu::g_instance.WaitAny(mapping,UINT64_C(20000000000))!=wgpu::WaitStatus::Success) {
   {std::lock_guard lock(mutex);failed=true;mapped=true;}
   condition.notify_one();
  }
#endif
 });
 {std::unique_lock lock(mutex);
  if(!condition.wait_for(lock,std::chrono::seconds(20),[]{return mapped;}))return -2;
  if(failed)return -3;
 }
 if(region) {
  const auto before_pack=std::chrono::steady_clock::now();int result=region_pack();
  if(std::getenv("SMB_GPU_TIMING")) {
   double bounds_ms=std::chrono::duration<double,std::milli>(before_pack-timing_begin).count();
   double pack_ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-before_pack).count();
   if(bounds_ms+pack_ms>20)fprintf(stderr,"SMB REGION STALL bounds_ms=%.3f pack_ms=%.3f bytes=%llu status=%d\n",bounds_ms,pack_ms,(unsigned long long)region_mapped_bytes,result);
  }
  return result;
 }
 auto* data=static_cast<const unsigned char*>(readback.GetConstMappedRange());
 if(!data)return -4;
 const auto timing_unpack=std::chrono::steady_clock::now();
 if(half_output==2){mapped_source=readback;mapped_frame_ready=true;return 0;}
 for(unsigned y=0;y<height;y++) {
  const auto* halfs=reinterpret_cast<const _Float16*>(data+size_t(y)*colorPitch);
  if(half_output)std::memcpy(reinterpret_cast<unsigned char*>(rgba)+size_t(y)*width*8,halfs,size_t(width)*8);
  else smb_half_to_float(halfs,rgba+size_t(y)*width*4,size_t(width)*4);
  std::memcpy(transmission+size_t(y)*width*4,data+size_t(colorPitch+pitch)*height+size_t(y)*pitch,width*4);
  if(!half_output)for(unsigned x=0;x<width;x++) {
   unsigned j=(y*width+x)*4;
   rgba[j+3]=1.f-(transmission[j]+transmission[j+1]+transmission[j+2])/(3.f*255.f);
  }
  std::memcpy(depths+size_t(y)*width,data+size_t(colorPitch)*height+size_t(y)*pitch,width*4);
 }
 readback.Unmap();
 if(std::getenv("SMB_GPU_TIMING")) {
  static unsigned samples;static double gpu_ms,unpack_ms,record_ms;
  const auto end=std::chrono::steady_clock::now();
  gpu_ms+=std::chrono::duration<double,std::milli>(timing_unpack-timing_begin).count();
  record_ms+=std::chrono::duration<double,std::milli>(timing_submit-timing_begin).count();
  unpack_ms+=std::chrono::duration<double,std::milli>(end-timing_unpack).count();
  if(++samples%120==0){fprintf(stderr,"SMB GPU TIMING frames=120 render_wait_ms=%.3f record_ms=%.3f unpack_ms=%.3f size=%ux%u\n",gpu_ms/120,record_ms/120,unpack_ms/120,width,height);gpu_ms=unpack_ms=record_ms=0;}
 }
 return 0;
}
