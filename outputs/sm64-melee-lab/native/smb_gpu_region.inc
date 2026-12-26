/* Exact GPU-derived occupied rectangle. Nothing is culled by a guessed fighter
 * box: darkening, additive effects and transmittance all participate. */
wgpu::ComputePipeline region_bounds_pipeline,region_pack_pipeline,region_tile_pipeline;
wgpu::BindGroupLayout region_bounds_layout,region_pack_layout,region_tile_layout;
wgpu::Buffer region_bounds,region_bounds_readback,region_params,region_storage,region_readback,region_tile_buffer;
uint64_t region_capacity,region_mapped_bytes;
uint64_t region_bounds_bytes;
unsigned region_x,region_y,region_width,region_height,region_color_pitch,region_plane_pitch;
unsigned region_tile_columns;
unsigned region_tile_size=16;
std::vector<SmbTransferTile> region_tiles;
bool region_frame_ready;
wgpu::Buffer mapped_source;

void region_initialize() {
 if(region_bounds_pipeline)return;
 const char* code=R"WGSL(
@group(0) @binding(0) var colors:texture_2d<f32>;
@group(0) @binding(1) var transmission:texture_2d<f32>;
@group(0) @binding(2) var<storage,read_write> bounds:array<atomic<u32>>;
@group(0) @binding(3) var depths:texture_depth_2d;
struct Params {x:u32,y:u32,width:u32,height:u32,color_pitch:u32,plane_pitch:u32,pad0:u32,pad1:u32}
@group(0) @binding(4) var<uniform> p:Params;
@group(0) @binding(5) var<storage,read_write> packed:array<u32>;
struct Tile {xy:vec2<u32>,size:vec2<u32>,atlas:vec2<u32>,constant_sample:u32,padding:u32}
@group(0) @binding(6) var<storage,read> tiles:array<Tile>;
var<workgroup> min_x:atomic<u32>;
var<workgroup> min_y:atomic<u32>;
var<workgroup> max_x:atomic<u32>;
var<workgroup> max_y:atomic<u32>;
var<workgroup> reference:vec4<u32>;
var<workgroup> different:atomic<u32>;
struct Sample {c:vec4<f32>,t:vec4<f32>,d:f32}
fn sample_at(at:vec2<i32>)->Sample {return Sample(textureLoad(colors,at,0),textureLoad(transmission,at,0),textureLoad(depths,at,0));}
fn sample_bits(s:Sample)->vec4<u32> {
 let t=vec4<u32>(round(s.t*255.0));
 return vec4<u32>(pack2x16float(s.c.rg),pack2x16float(s.c.ba),bitcast<u32>(s.d),t.x|(t.y<<8u)|(t.z<<16u)|(t.w<<24u));
}
@compute @workgroup_size(16,16)
fn find_bounds(@builtin(workgroup_id) group:vec3<u32>,@builtin(local_invocation_index) index:u32) {
 let dimensions=textureDimensions(colors);
 let origin=group.xy*16u;
 let tile_xy=origin>>vec2<u32>(p.pad0);
 let tile_origin=tile_xy<<vec2<u32>(p.pad0);
 let tile_index=tile_xy.y*p.y+tile_xy.x;
 // Outlined tiles require their own neighborhood even for constant
 // interiors. Skip the uniform test and reduce occupancy once per group.
 if(p.pad1!=0u){
  if(index==0u){atomicStore(&different,0u);}
  workgroupBarrier();
  let xy=origin+vec2<u32>(index%16u,index/16u);
  if(all(xy<dimensions)){
   let at=vec2<i32>(xy);
   let c=textureLoad(colors,at,0);
   let t=textureLoad(transmission,at,0);
   if(any(abs(c.rgb)>=vec3<f32>(0.00001))||c.a< -0.01||any(t.rgb<=vec3<f32>(0.99999))){
    // Copy a neighbor only when the filter can cross that edge.
    let q=xy-tile_origin;
    let side=(1u<<p.pad0)-p.pad1;
    let edges=select(0u,4u,q.x<p.pad1)|select(0u,8u,q.x>=side)|
              select(0u,16u,q.y<p.pad1)|select(0u,32u,q.y>=side);
    // Match the GL rim shader's 8-bit owner ID. Effects do not seed
    // fighter outlines, but their color and depth still composite normally.
    let owner=u32(round(t.a*255.0));
    let rim=owner>=1u && owner<=8u;
    atomicOr(&different,1u|select(0u,2u|edges,rim)|select(0u,64u,any(c.rgb<vec3<f32>(0.0))));
   }
  }
  workgroupBarrier();
  if(index==0u&&atomicLoad(&different)!=0u){
   atomicOr(&bounds[4u+tile_index],atomicLoad(&different));
   // CPU already visits the mask to expand edges and form the fallback bounds.
  }
  return;
 }
 if(index==0u){atomicStore(&min_x,dimensions.x);atomicStore(&min_y,dimensions.y);atomicStore(&max_x,0u);atomicStore(&max_y,0u);atomicStore(&different,0u);reference=sample_bits(sample_at(vec2<i32>(tile_origin)));}
 workgroupBarrier();
 for(var j=index;j<324u;j+=256u) {
  let local=vec2<i32>(i32(j%18u)-1,i32(j/18u)-1);
  let pixel=vec2<i32>(origin)+local;
  let at=clamp(pixel,vec2<i32>(0),vec2<i32>(dimensions)-vec2<i32>(1));
  let s=sample_at(at);
  if(any(sample_bits(s)!=reference)){atomicOr(&different,1u);}
  if(all(local>=vec2<i32>(0))&&all(local<vec2<i32>(16))&&all(pixel>=vec2<i32>(0))&&all(pixel<vec2<i32>(dimensions))) {
   let c=abs(s.c.rgb);let t=s.t.rgb;
   if(max(max(c.x,c.y),c.z)>=0.00001||min(min(t.x,t.y),t.z)<=0.99999) {
    let xy=vec2<u32>(pixel);atomicMin(&min_x,xy.x);atomicMin(&min_y,xy.y);atomicMax(&max_x,xy.x+1u);atomicMax(&max_y,xy.y+1u);
   }
  }
 }
 workgroupBarrier();
 if(index==0u) {
  if(atomicLoad(&max_x)>0u){atomicMin(&bounds[0],atomicLoad(&min_x));atomicMin(&bounds[1],atomicLoad(&min_y));atomicMax(&bounds[2],atomicLoad(&max_x));atomicMax(&bounds[3],atomicLoad(&max_y));atomicOr(&bounds[4u+tile_index],1u);}
  if(atomicLoad(&different)>0u){atomicOr(&bounds[4u+tile_index],2u);}
  if(all(origin==tile_origin)){let base=4u+p.width+tile_index*4u;for(var k=0u;k<4u;k++){atomicStore(&bounds[base+k],reference[k]);}}
 }
}
// Only replace depth when a particle advanced it beyond the half-float
// rounding interval. This also protects the colored rim.
fn scene_depth(at:vec2<i32>,c:vec4<f32>,t:vec4<u32>)->f32 {
 let d=textureLoad(depths,at,0);
 let behind=t.w>=1u && t.w<=8u && c.a>0.0 && d>c.a+max(0.00000006,c.a*0.00055);
 return select(d,c.a,behind);
}
@compute @workgroup_size(16,16)
fn pack_region(@builtin(global_invocation_id) gid:vec3<u32>) {
 if(gid.x>=p.width||gid.y>=p.height){return;}
 let at=vec2<i32>(gid.xy+vec2<u32>(p.x,p.y));
 let c=textureLoad(colors,at,0);
 let t=vec4<u32>(round(textureLoad(transmission,at,0)*255.0));
 let color_at=(gid.y*p.color_pitch)/4u+gid.x*2u;
 packed[color_at]=pack2x16float(c.rg);packed[color_at+1u]=pack2x16float(c.ba);
 let plane_at=(gid.y*p.plane_pitch)/4u+gid.x;
 packed[(p.color_pitch*p.height)/4u+plane_at]=bitcast<u32>(scene_depth(at,c,t));
 packed[((p.color_pitch+p.plane_pitch)*p.height)/4u+plane_at]=t.x|(t.y<<8u)|(t.z<<16u)|(t.w<<24u);
}
@compute @workgroup_size(16,16)
fn pack_tiles(@builtin(global_invocation_id) gid:vec3<u32>,@builtin(workgroup_id) group:vec3<u32>) {
 // Adjacent cells share a 2*gutter strip. Only the left cell writes it.
 let flags=tiles[group.z].padding;
 let gutter=flags&255u;
 if((flags&256u)!=0u&&gid.x<2u*gutter){return;}
 let cell=p.x+2u*gutter;
 if(gid.x>=cell||gid.y>=cell||group.z>=p.pad1){return;}
 let tile=tiles[group.z];
 if(tile.constant_sample>0u&&any(gid.xy!=vec2<u32>(0))){return;}
 let dimensions=textureDimensions(colors);
 let at=clamp(vec2<i32>(tile.xy)+(vec2<i32>(gid.xy)-vec2<i32>(i32(gutter)))*select(1,0,tile.constant_sample>0u),vec2<i32>(0),vec2<i32>(dimensions)-vec2<i32>(1));
 let dst=tile.atlas+gid.xy;
 let c=textureLoad(colors,at,0);
 let t=vec4<u32>(round(textureLoad(transmission,at,0)*255.0));
 let color_at=(dst.y*p.color_pitch)/4u+dst.x*2u;
 packed[color_at]=pack2x16float(c.rg);packed[color_at+1u]=pack2x16float(c.ba);
 let plane_at=(dst.y*p.plane_pitch)/4u+dst.x;
 packed[(p.color_pitch*p.height)/4u+plane_at]=bitcast<u32>(scene_depth(at,c,t));
 packed[((p.color_pitch+p.plane_pitch)*p.height)/4u+plane_at]=t.x|(t.y<<8u)|(t.z<<16u)|(t.w<<24u);
}
)WGSL";
 wgpu::ShaderSourceWGSL wgsl{};wgsl.code=code;
 wgpu::ShaderModuleDescriptor shader{};shader.nextInChain=&wgsl;
 auto module=webgpu::g_device.CreateShaderModule(&shader);
 wgpu::BindGroupLayoutEntry layout_entries[7]{};
 for(unsigned i=0;i<7;i++){layout_entries[i].binding=i;layout_entries[i].visibility=wgpu::ShaderStage::Compute;}
 for(unsigned i=0;i<2;i++){layout_entries[i].texture.sampleType=wgpu::TextureSampleType::UnfilterableFloat;layout_entries[i].texture.viewDimension=wgpu::TextureViewDimension::e2D;}
 layout_entries[2].buffer.type=wgpu::BufferBindingType::Storage;
 layout_entries[3].texture.sampleType=wgpu::TextureSampleType::Depth;layout_entries[3].texture.viewDimension=wgpu::TextureViewDimension::e2D;
 layout_entries[4].buffer.type=wgpu::BufferBindingType::Uniform;layout_entries[5].buffer.type=wgpu::BufferBindingType::Storage;
 layout_entries[6].buffer.type=wgpu::BufferBindingType::ReadOnlyStorage;
 wgpu::BindGroupLayoutEntry bounds_entries[5]={layout_entries[0],layout_entries[1],layout_entries[2],layout_entries[3],layout_entries[4]};
 wgpu::BindGroupLayoutDescriptor layout{};layout.entryCount=5;layout.entries=bounds_entries;
 region_bounds_layout=webgpu::g_device.CreateBindGroupLayout(&layout);
 wgpu::BindGroupLayoutEntry pack_entries[5]={layout_entries[0],layout_entries[1],layout_entries[3],layout_entries[4],layout_entries[5]};
 layout.entryCount=5;layout.entries=pack_entries;region_pack_layout=webgpu::g_device.CreateBindGroupLayout(&layout);
 wgpu::BindGroupLayoutEntry tile_entries[6]={pack_entries[0],pack_entries[1],pack_entries[2],pack_entries[3],pack_entries[4],layout_entries[6]};
 layout.entryCount=6;layout.entries=tile_entries;region_tile_layout=webgpu::g_device.CreateBindGroupLayout(&layout);
 wgpu::PipelineLayoutDescriptor pipeline_layout{};pipeline_layout.bindGroupLayoutCount=1;pipeline_layout.bindGroupLayouts=&region_bounds_layout;
 wgpu::ComputePipelineDescriptor pipeline{};pipeline.compute.module=module;
 pipeline.layout=webgpu::g_device.CreatePipelineLayout(&pipeline_layout);
 pipeline.label="SM64 exact occupied pixels";pipeline.compute.entryPoint="find_bounds";
 region_bounds_pipeline=webgpu::g_device.CreateComputePipeline(&pipeline);
 pipeline_layout.bindGroupLayouts=&region_pack_layout;pipeline.layout=webgpu::g_device.CreatePipelineLayout(&pipeline_layout);
 pipeline.label="SM64 lossless region transfer";pipeline.compute.entryPoint="pack_region";
 region_pack_pipeline=webgpu::g_device.CreateComputePipeline(&pipeline);
 pipeline_layout.bindGroupLayouts=&region_tile_layout;pipeline.layout=webgpu::g_device.CreatePipelineLayout(&pipeline_layout);
 pipeline.label="SM64 lossless tile transfer";pipeline.compute.entryPoint="pack_tiles";region_tile_pipeline=webgpu::g_device.CreateComputePipeline(&pipeline);
 wgpu::BufferDescriptor buffer{};buffer.size=16+512*512*20;
 buffer.usage=wgpu::BufferUsage::Storage|wgpu::BufferUsage::CopySrc|wgpu::BufferUsage::CopyDst;
 region_bounds=webgpu::g_device.CreateBuffer(&buffer);
 buffer.usage=wgpu::BufferUsage::CopyDst|wgpu::BufferUsage::MapRead;
 region_bounds_readback=webgpu::g_device.CreateBuffer(&buffer);
 buffer.size=65536*sizeof(SmbTransferTile);buffer.usage=wgpu::BufferUsage::Storage|wgpu::BufferUsage::CopyDst;region_tile_buffer=webgpu::g_device.CreateBuffer(&buffer);
 buffer.size=32;buffer.usage=wgpu::BufferUsage::Uniform|wgpu::BufferUsage::CopyDst;
 region_params=webgpu::g_device.CreateBuffer(&buffer);
}
/* Reuse bounded scratch space across frames, including camera and world
 * transitions at the same framebuffer size. */
static std::vector<uint32_t> region_initial_bounds;
static std::vector<unsigned char> region_tile_mask;
static std::vector<std::array<uint32_t,4>> region_tile_values;
static std::vector<unsigned> region_previous_row, region_current_row;
static uint64_t region_readback_capacity;

void region_find(wgpu::CommandEncoder& encoder) {
 const char* setting=std::getenv("SMB_GPU_TILE_SIZE");unsigned requested=setting?std::atoi(setting):(half_output==4?32:16);
 region_tile_size=requested==32||requested==64?requested:16;
 unsigned shift=region_tile_size==16?4:region_tile_size==32?5:6;
 unsigned columns=(width+region_tile_size-1)/region_tile_size,rows=(height+region_tile_size-1)/region_tile_size;
 // Outlined scenes use only the mask. No uniform reference samples.
 region_bounds_bytes=16+uint64_t(columns)*rows*(half_output==4?4:20);
 uint32_t parameters[8]={0,columns,columns*rows,0,0,0,shift,half_output==4?SMB_ROYALE_GUTTER:0u};webgpu::g_queue.WriteBuffer(region_params,0,parameters,sizeof parameters);
 region_initial_bounds.assign(region_bounds_bytes/4,0);
 region_initial_bounds[0]=width;region_initial_bounds[1]=height;
 webgpu::g_queue.WriteBuffer(region_bounds,0,region_initial_bounds.data(),region_bounds_bytes);
 wgpu::BindGroupEntry entries[5]{};
 entries[0].binding=0;entries[0].textureView=color.CreateView();
 entries[1].binding=1;entries[1].textureView=transmittance.CreateView();
 entries[2].binding=2;entries[2].buffer=region_bounds;entries[2].size=region_bounds_bytes;
 entries[3].binding=3;entries[3].textureView=depth.CreateView();
 entries[4].binding=4;entries[4].buffer=region_params;entries[4].size=32;
 wgpu::BindGroupDescriptor group{};group.layout=region_bounds_layout;group.entryCount=5;group.entries=entries;
 auto bind=webgpu::g_device.CreateBindGroup(&group);
 auto pass=encoder.BeginComputePass();pass.SetPipeline(region_bounds_pipeline);pass.SetBindGroup(0,bind);
 pass.DispatchWorkgroups((width+15)/16,(height+15)/16);pass.End();
 encoder.CopyBufferToBuffer(region_bounds,0,region_bounds_readback,0,region_bounds_bytes);
}
int region_pack() {
 const auto* b=static_cast<const uint32_t*>(region_bounds_readback.GetConstMappedRange(0,region_bounds_bytes));
 if(!b){region_bounds_readback.Unmap();return -5;}
 const unsigned gutter=half_output==4?SMB_ROYALE_GUTTER:1u;
 unsigned x0=b[0],y0=b[1],x1=b[2],y1=b[3];
 unsigned columns=(width+region_tile_size-1)/region_tile_size,rows=(height+region_tile_size-1)/region_tile_size;
 auto& mask=region_tile_mask;
 mask.assign(columns*rows,0);
 bool positive=half_output==4;
 for(unsigned y=0;y<rows;y++)for(unsigned x=0;x<columns;x++)if(b[4+y*columns+x]&1) {
  const unsigned flags=half_output==4?b[4+y*columns+x]:~0u;
  if(half_output==4){
   x0=std::min(x0,x*region_tile_size);y0=std::min(y0,y*region_tile_size);
   x1=std::max(x1,(x+1)*region_tile_size);y1=std::max(y1,(y+1)*region_tile_size);
  }
  if(flags&64u)positive=false;
  const unsigned l=x-unsigned(x&&(flags&4u)),r=x+unsigned(x+1<columns&&(flags&8u));
  const unsigned t=y-unsigned(y&&(flags&16u)),bot=y+unsigned(y+1<rows&&(flags&32u));
  for(unsigned ny=t;ny<=bot;ny++)for(unsigned nx=l;nx<=r;nx++)mask[ny*columns+nx]|=(flags&2u)?3u:1u;
 }
 region_tiles.clear();
 if(!std::getenv("SMB_GPU_RECT_TRANSFER")) {
  auto& values=region_tile_values;
  auto& previous=region_previous_row;
  auto& current=region_current_row;
  values.clear();
  previous.assign(columns,UINT32_MAX);
  current.resize(columns);
  auto value_at=[&](unsigned i){std::array<uint32_t,4> value;std::memcpy(value.data(),b+4+columns*rows+i*4,16);return value;};
  for(unsigned y=0;y<rows;y++) {
   std::fill(current.begin(),current.end(),UINT32_MAX);
   for(unsigned x=0;x<columns;) {
    unsigned i=y*columns+x;if(!mask[i]){x++;continue;}
    bool uniform=half_output!=4&&!(b[4+i]&2);auto value=uniform?value_at(i):std::array<uint32_t,4>{};unsigned end=x+1;
    if(uniform)while(end<columns&&mask[y*columns+end]&&!(b[4+y*columns+end]&2)&&value_at(y*columns+end)==value)end++;
    SmbTransferTile tile={x*region_tile_size,y*region_tile_size,std::min(width,end*region_tile_size)-x*region_tile_size,std::min(region_tile_size,height-y*region_tile_size),0,0,(uint32_t)uniform,gutter};
    if(half_output==4&&!(mask[i]&2u))tile.padding|=SMB_TILE_NO_RIM;
    unsigned prior=previous[x];
    if(uniform&&prior!=UINT32_MAX&&region_tiles[prior].uniform&&region_tiles[prior].width==tile.width&&region_tiles[prior].y+region_tiles[prior].height==tile.y&&values[prior]==value) {
     region_tiles[prior].height+=tile.height;current[x]=prior;
    } else {current[x]=region_tiles.size();region_tiles.push_back(tile);values.push_back(value);}
    x=end;
   }
   previous.swap(current);
  }
 }
 region_bounds_readback.Unmap();
 if(x0>=width||y0>=height||x1<=x0||y1<=y0){x0=y0=0;x1=y1=1;}
 else {
  /* Keep enough neighboring samples for both filtering and outlines.
   * Buckets also avoid reallocating GL textures for every animation pose. */
  x0=x0>gutter?((x0-gutter)/64)*64:0;y0=y0>gutter?((y0-gutter)/64)*64:0;
  x1=std::min(width,((x1+gutter+63)/64)*64);y1=std::min(height,((y1+gutter+63)/64)*64);
 }
 region_x=x0;region_y=y0;region_width=x1-x0;region_height=y1-y0;
 unsigned rectangle_width=region_width,rectangle_height=region_height;
 unsigned regular=0,uniform_count=0;for(auto tile:region_tiles)if(tile.uniform)uniform_count++;else regular++;
 /* A compact atlas avoids very tall textures and their repeated growth during
  * dense effects. This changes placement only, never source samples. */
 region_tile_columns=0;while(region_tile_columns*region_tile_columns<regular)region_tile_columns++;
 unsigned cell=region_tile_size+2*gutter;
 if(!region_tiles.empty()){
  region_width=regular?region_tile_columns*cell:std::min<unsigned>(256,std::max(1u,uniform_count));
  unsigned regular_height=regular?((regular+region_tile_columns-1)/region_tile_columns)*cell:0;
  region_height=regular_height+(uniform_count+region_width-1)/region_width;
  unsigned r=0,u=0;for(auto& tile:region_tiles)if(tile.uniform){tile.atlas_x=u%region_width;tile.atlas_y=regular_height+u/region_width;u++;}else{tile.atlas_x=(r%region_tile_columns)*cell;tile.atlas_y=(r/region_tile_columns)*cell;r++;}
 }
 // Keep adjacent source tiles adjacent in the atlas. Their filter
 // neighborhoods then refer to identical samples, including the outline.
 if(half_output==4&&regular>=4&&!uniform_count&&!std::getenv("SMB_GPU_SEPARATE_TILES")){
  const unsigned stride=(region_width+63u)&~63u;
  unsigned x=0,y=0;
  const SmbTransferTile* prev=nullptr;
  for(auto& tile:region_tiles){
   bool join=prev&&prev->y==tile.y&&prev->x+region_tile_size==tile.x;
   if(x+(join?region_tile_size:cell)>stride){y+=cell;x=0;join=false;}
   if(join){x-=2*gutter;tile.padding|=256u;}
   tile.atlas_x=x;tile.atlas_y=y;x+=cell;
   prev=&tile;
  }
  region_width=stride;region_height=y+cell;
 }
 region_color_pitch=(region_width*8+255)&~255u;region_plane_pitch=(region_width*4+255)&~255u;
 uint64_t bytes=uint64_t(region_color_pitch+2*region_plane_pitch)*region_height;
 const uint64_t full_bytes=uint64_t(colorPitch+2*pitch)*height;
 wgpu::Limits limits{};webgpu::g_device.GetLimits(&limits);
 if(bytes>limits.maxStorageBufferBindingSize||bytes>full_bytes||region_width>limits.maxTextureDimension2D||region_height>limits.maxTextureDimension2D||region_tiles.size()>limits.maxComputeWorkgroupsPerDimension) {
  region_tiles.clear();region_tile_columns=0;region_width=rectangle_width;region_height=rectangle_height;
  region_color_pitch=(region_width*8+255)&~255u;region_plane_pitch=(region_width*4+255)&~255u;
  bytes=uint64_t(region_color_pitch+2*region_plane_pitch)*region_height;
 }
 if(bytes>limits.maxStorageBufferBindingSize||bytes>limits.maxBufferSize)return -6;
 if(bytes>region_capacity||bytes>region_readback_capacity) {
  /* Grow toward the actual packed image, never preallocate a full
   * frame for a fighter, HUD, or small particle effect. */
  // Reserve the typical 4K combat working set before the first burst.
  uint64_t capacity=half_output==4&&height>=2160?32u<<20:65536;
  while(capacity<bytes)capacity*=2;
  capacity=std::min({capacity,limits.maxBufferSize,full_bytes});
  wgpu::BufferDescriptor buffer{};
  buffer.size=capacity;
  buffer.usage=wgpu::BufferUsage::Storage|wgpu::BufferUsage::CopySrc;
  region_storage=webgpu::g_device.CreateBuffer(&buffer);
  buffer.usage=wgpu::BufferUsage::CopyDst|wgpu::BufferUsage::MapRead;
  region_readback=webgpu::g_device.CreateBuffer(&buffer);
  region_capacity=region_readback_capacity=capacity;
  if(std::getenv("SMB_GPU_TIMING"))fprintf(stderr,"SMB REGION CAPACITY bytes=%llu\n",(unsigned long long)capacity);
 }
 uint32_t parameters[8]={region_tiles.empty()?region_x:region_tile_size,region_y,region_width,region_height,region_color_pitch,region_plane_pitch,region_tile_columns,(uint32_t)region_tiles.size()};
 webgpu::g_queue.WriteBuffer(region_params,0,parameters,sizeof parameters);
 if(!region_tiles.empty())webgpu::g_queue.WriteBuffer(region_tile_buffer,0,region_tiles.data(),region_tiles.size()*sizeof(SmbTransferTile));
 wgpu::BindGroupEntry entries[6]{};
 entries[0].binding=0;entries[0].textureView=color.CreateView();
 entries[1].binding=1;entries[1].textureView=transmittance.CreateView();
 entries[2].binding=3;entries[2].textureView=depth.CreateView();
 entries[3].binding=4;entries[3].buffer=region_params;entries[3].size=32;
 entries[4].binding=5;entries[4].buffer=region_storage;entries[4].size=bytes;
 entries[5].binding=6;entries[5].buffer=region_tile_buffer;entries[5].size=std::max<size_t>(8,region_tiles.size()*sizeof(SmbTransferTile));
 wgpu::BindGroupDescriptor group{};group.layout=region_tiles.empty()?region_pack_layout:region_tile_layout;group.entryCount=region_tiles.empty()?5:6;group.entries=entries;
 auto bind=webgpu::g_device.CreateBindGroup(&group);
 auto encoder=webgpu::g_device.CreateCommandEncoder();auto pass=encoder.BeginComputePass();
 pass.SetPipeline(region_tiles.empty()?region_pack_pipeline:region_tile_pipeline);pass.SetBindGroup(0,bind);
 if(region_tiles.empty())pass.DispatchWorkgroups((region_width+15)/16,(region_height+15)/16);else pass.DispatchWorkgroups((cell+15)/16,(cell+15)/16,region_tiles.size());pass.End();
 encoder.CopyBufferToBuffer(region_storage,0,region_readback,0,bytes);auto command=encoder.Finish();webgpu::g_queue.Submit(1,&command);
 auto mapping=region_readback.MapAsync(wgpu::MapMode::Read,0,bytes,wgpu::CallbackMode::WaitAnyOnly,
  [](wgpu::MapAsyncStatus status,wgpu::StringView){failed=status!=wgpu::MapAsyncStatus::Success;});
 if(webgpu::g_instance.WaitAny(mapping,UINT64_C(20000000000))!=wgpu::WaitStatus::Success||failed)return -7;
 // After packing only, annotate the CPU copy. Old hosts ignore padding.
 if(positive&&!region_tiles.empty())region_tiles[0].padding|=0x80000000u;
 region_mapped_bytes=bytes;mapped_source=region_readback;mapped_frame_ready=region_frame_ready=true;
 static unsigned logs;if(std::getenv("SMB_GPU_TIMING")&&logs++%120==0)
  fprintf(stderr,"SMB REGION surface=%ux%u atlas=%ux%u tiles=%u bytes=%llu full_bytes=%llu\n",width,height,region_width,region_height,(unsigned)region_tiles.size(),(unsigned long long)bytes,(unsigned long long)(uint64_t(colorPitch+pitch*2)*height));
 return 0;
}
