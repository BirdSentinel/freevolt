#version 450
// Pipeline specialization removes model lighting/deformation code entirely
// from ordinary world draws, reducing register pressure on small GPUs.
layout(constant_id=0) const uint worldOnly=0u;
// Keep shared-edge positions consistent through driver shader optimization.
invariant gl_Position;
layout(location=0) in vec4 position;
layout(location=1) in vec4 color;
layout(location=2) in vec2 uv;
layout(location=3) in vec4 fog;
layout(location=4) in vec4 atlas;


layout(location=3) flat out vec4 outAtlas;
layout(location=2) centroid out vec4 outFog;
layout(location=0) centroid out vec4 outColor;
layout(location=1) centroid out vec2 outUV;
layout(location=4) flat out uint outMaterial;
layout(location=5) flat out vec2 outAlpha;
layout(location=6) flat out uint outCull;
struct Camera { vec4 rowX; vec4 rowY; vec4 rowZ; vec4 projection; vec4 fogParams; };
layout(std430,set=1,binding=0) readonly buffer Cameras { Camera cameras[]; };
struct Model { vec4 data[12]; };
layout(std430,set=1,binding=1) readonly buffer Models { Model models[]; };
struct Draw { uvec4 indices; vec4 alpha; };
layout(std430,set=1,binding=2) readonly buffer Draws { Draw draws[]; };
layout(std140,set=1,binding=3) uniform PrimaryCamera { Camera primaryCamera; };
layout(push_constant) uniform Screen { vec2 size; layout(offset=16) uint cameraIndex; } screen;
struct ModelVertex { vec4 normal; vec4 light; };
layout(std430,set=1,binding=4) readonly buffer ModelVertices { ModelVertex modelVertices[]; };
struct Light { vec4 position; vec4 direction; vec4 colour; vec4 axisX; vec4 axisY; vec4 axisZ; };
layout(std430,set=1,binding=5) readonly buffer Lights { Light lights[]; };
vec3 modelLight(vec3 position,vec3 normal,uint first,uint count){
    ivec3 result=ivec3(0);bool shadowed=false;
    for(uint i=0;i<count;++i){Light light=lights[first+i];uint type=uint(light.position.w);
        precise vec3 delta=light.position.xyz-position;
        if(type==4){
            if(!shadowed){vec3 p=-delta;vec3 d=vec3(dot(p,light.axisX.xyz),dot(p,light.axisY.xyz),dot(p,light.axisZ.xyz));
                if(all(lessThanEqual(abs(d),light.colour.xyz))){result+=ivec3(int(light.axisX.w));shadowed=true;}}
            continue;
        }
        precise float squared=dot(delta,delta);if(squared>=light.colour.w)continue;
        precise float amount=1.0-squared/light.colour.w;
        if(type==1||type==3){precise float angle=dot(delta,normal);if(angle<=0.0)continue;amount*=angle/sqrt(squared);}
        if(type==2||type==3){precise float cone=(-dot(light.direction.xyz,delta)/sqrt(squared)-1.0)*light.direction.w+1.0;if(cone<=0.0)continue;amount*=cone;}
        // Preserve the legacy FTOL rounding and signed integer accumulation.
        precise float rounded=amount*256.0+8388608.0;int multiplier=floatBitsToInt(rounded)&0xffffff;
        result+=(ivec3(light.colour.xyz)*multiplier)>>8;
    }
    return vec3(result);
}
void main() {
    uvec4 draw=draws[gl_InstanceIndex].indices;
    outMaterial=draw.z&0xffffffu;
    outCull=(draw.z>>24)&3u;
    outAlpha=draws[gl_InstanceIndex].alpha.xy;
    outAtlas=atlas;
    if(worldOnly==0u&&(draw.z&0x04000000u)!=0u){
        Model canvas=models[draw.y];
        uint canvasFlags=uint(canvas.data[1].w);
        vec2 xy=position.xy+vec2(0.5);
        xy=vec2(320.0,240.0)+(xy-vec2(320.0,240.0))*canvas.data[0].zw;
        float w=position.w==0.0?1.0:1.0/position.w;
        float depth=(canvasFlags&2u)!=0u?1.0-position.z:0.5;
        gl_Position=vec4((xy/screen.size*2.0-1.0)*w,depth*w,w);
        outColor=color.bgra;
        outUV=(outMaterial>>1)==0u?vec2(0):uv*canvas.data[0].xy;
        outFog=vec4(canvas.data[1].rgb,(canvasFlags&1u)!=0u?1.0-fog.a:0.0);
        outAtlas=vec4(0);return;
    }
    if(position.w==0.0||(position.w<0.0&&draw.y!=0)){
        Camera camera=draw.x==0?primaryCamera:cameras[draw.x];
        vec4 p=vec4(position.xyz,1.0);
        vec4 shaded=color;vec2 texcoord=uv;
        float verticalFog=fog.a;
        bool environmentSurface=camera.fogParams.z!=0.0;
        if(worldOnly==0u&&position.w<0.0){
            Model model=models[draw.y];
            environmentSurface=environmentSurface||model.data[6].w!=0.0;
            ModelVertex vertex;
            if(model.data[6].w==4.0){vertex.normal=vec4(uv,atlas.x,0);vertex.light=vec4(0);}
            else vertex=modelVertices[uint(model.data[8].w)+uint(-position.w-1.0)];
            vec4 normal=vertex.normal;vec4 light=vertex.light;
            // Kind 3 retains world topology and supplies only final positions.
            // Lighting still uses the original position, as in the CPU path.
            if(model.data[11].x==3.0)light.rgb=vec3(0);
            if(model.data[11].w>0.0)light.rgb=modelLight(position.xyz,normal.xyz,uint(model.data[8].x),uint(model.data[11].w));
            if(model.data[11].x==3.0)p.xyz=vertex.light.xyz;
            else if(model.data[11].x!=0.0){
                vec3 delta=p.xyz-model.data[10].xyz;float distance=length(delta);
                if(distance>0.0){
                    float amount=0.0;
                    if(model.data[11].x==1.0&&distance<model.data[10].w)amount=-min((model.data[10].w-distance)*model.data[11].y,distance*model.data[11].z);
                    if(model.data[11].x==2.0)amount=max(0.0,(model.data[11].y-abs(model.data[10].w-distance))*model.data[11].z);
                    p.xyz+=delta*(amount/distance);
                }
            }
            vec4 local=vec4(p.xyz*model.data[8].z,1.0);
            p=vec4(dot(model.data[0],local),dot(model.data[1],local),dot(model.data[2],local),1.0);
            shaded.rgb=clamp(round(color.rgb*255.0)+light.rgb+model.data[8].y,0.0,255.0)/255.0;
            if(model.data[9].w>0.0&&(model.data[6].w==0.0||atlas.w>=0.0))shaded.a=floor(round(color.a*255.0)*max(0.0,255.0-trunc(abs((normal.w+model.data[9].x-model.data[9].y)*model.data[9].z)))/255.0)/255.0;
            if(model.data[9].w<0.0){
                precise float mirrorFog=(model.data[9].x-p.y)*model.data[9].y+model.data[9].z;
                verticalFog=floor(clamp(mirrorFog,0.0,255.0))/255.0;
                if(model.data[9].w==-2.0)shaded.rgb=floor(round(shaded.rgb*255.0)*(1.0-clamp(mirrorFog/255.0,0.0,1.0)))/255.0;
                p.y=2.0*model.data[9].x-p.y;
            }
            if(model.data[6].w!=0.0){
                if(model.data[6].w>=2.0){
                    vec3 z=normalize(position.xyz-model.data[5].xyz);
                    vec3 x=cross(model.data[6].xyz,z);vec3 y=cross(z,x);
                    texcoord=vec2(dot(normal.xyz,x),dot(normal.xyz,y))*model.data[5].w+vec2(model.data[3].w,model.data[4].w);
                }else texcoord=vec2(dot(normal.xyz,model.data[3].xyz)+model.data[3].w,dot(normal.xyz,model.data[4].xyz)+model.data[4].w);
                if(model.data[6].w<3.0){
                vec3 lit=clamp(model.data[7].rgb+light.rgb,0.0,255.0);
                float percent=model.data[7].w;
                if(percent!=100.0)lit=trunc((lit+1.0)*percent/100.0);
                shaded.rgb=floor(lit*shaded.a)/255.0;shaded.a=1.0;
                }
            }
        }
        vec3 eye=vec3(dot(camera.rowX,p),dot(camera.rowY,p),dot(camera.rowZ,p));
        // Reversed floating-point depth. Compute the reversed numerator
        // directly: subtracting the old projected depth from 1 would retain
        // its lost distant precision (and cause wall/decal z-fighting).
        float reversedDepth=(1.0-camera.projection.z)*eye.z+camera.projection.w;
        // Environment highlights are coplanar overlays. Independent base/model
        // transforms can round to neighbouring depth values as the view moves.
        // Bias only the non-depth-writing highlight towards the viewer; retain
        // normal depth testing so intervening objects still occlude it.
        if(environmentSurface)reversedDepth+=abs(reversedDepth)*0.000004;
        gl_Position=vec4((eye.xy+camera.projection.xy*eye.z)/screen.size*2.0-eye.z,reversedDepth,eye.z);
        outFog=vec4(fog.rgb,(1.0-clamp(min(255.0,(camera.fogParams.y-eye.z)*camera.fogParams.x)-verticalFog*255.0,0.0,255.0)/255.0)*camera.fogParams.w);
        outColor=shaded;outUV=texcoord;return;
    }
    float w=1.0/position.w;
    // Legacy preprojected vertices still supply forward [0,1] depth.
    gl_Position=vec4((position.xy/screen.size*2.0-1.0)*w,(1.0-position.z)*w,w);
    outColor=color; outUV=uv; outFog=fog;
}
