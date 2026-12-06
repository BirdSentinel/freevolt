#version 450
#ifdef BINDLESS
#extension GL_EXT_nonuniform_qualifier : require
layout(set=0,binding=0) uniform sampler2D images[];
layout(location=4) flat in uint material;
#define image images[nonuniformEXT(material)]
#else
layout(set=0,binding=0) uniform sampler2D image;
#endif
layout(location=0) centroid in vec4 color;
layout(location=1) centroid in vec2 uv;
layout(location=2) centroid in vec4 fog;
layout(location=3) flat in vec4 atlas;
layout(location=0) out vec4 outColor;
layout(location=5) flat in vec2 alpha;
layout(location=6) flat in uint cull;
layout(push_constant) uniform InsetClip {
    layout(offset=32) vec4 rect;
    vec2 corner;
} insetClip;
// Atlas mip texels must lie wholly inside this polygon's texture region.
// Align bounds independently at both trilinear levels: merely insetting base UVs
// cannot prevent an anisotropic/skinny triangle from sampling adjacent artwork.
vec4 atlasBounds(float lod) {
    vec2 size=vec2(textureSize(image,int(lod)));
    vec2 low=(ceil(atlas.xy*size)+0.5)/size;
    vec2 high=(floor(atlas.zw*size)-0.5)/size;
    return vec4(low,high);
}
void main() {
    // Keep implicit texture derivatives before any discard: helper lanes are
    // needed at primitive edges, including on drivers without bindless support.
    vec4 texel;
    if(atlas.z>atlas.x && atlas.w>atlas.y && textureQueryLevels(image)>1){
        vec2 extent=(atlas.zw-atlas.xy)*vec2(textureSize(image,0));
        float maxLevel=max(0.0,floor(log2(min(extent.x,extent.y)))-1.0);
        float lod=clamp(textureQueryLod(image,uv).x,0.0,min(maxLevel,float(textureQueryLevels(image)-1)));
        vec4 lower=atlasBounds(floor(lod));
        vec2 lowerUV=clamp(uv,lower.xy,lower.zw);
        if(lod==floor(lod)){
            // Magnified/nearby surfaces need just one bilinear lookup.
            texel=textureLod(image,lowerUV,lod);
        }else{
            vec4 upper=atlasBounds(ceil(lod));
            vec2 upperUV=clamp(uv,upper.xy,upper.zw);
            if(all(equal(lowerUV,upperUV))){
                // Away from atlas borders both mip levels use the same UV.
                // Let the sampler perform trilinear filtering in one lookup.
                texel=textureLod(image,lowerUV,lod);
            }else{
                // Preserve independently clamped levels at artwork boundaries.
                texel=mix(textureLod(image,lowerUV,floor(lod)),
                          textureLod(image,upperUV,ceil(lod)),fract(lod));
            }
        }
    } else texel=texture(image,uv);
    if(insetClip.corner.x>0.0 && insetClip.corner.y>0.0){
        vec2 edge=min(gl_FragCoord.xy-insetClip.rect.xy,insetClip.rect.zw-gl_FragCoord.xy);
        if(edge.x/insetClip.corner.x+edge.y/insetClip.corner.y<1.0) discard;
    }
    if((cull==1&&!gl_FrontFacing)||(cull==2&&gl_FrontFacing))discard;
    vec4 diffuse=clamp(color,0.0,1.0);
    outColor=texel*diffuse;
    outColor.a=texel.a*(alpha.y!=0?diffuse.a:1.0);
    // Original texture alpha for cutouts/clouds; diffuse modulation for fades and UI.
    // The original alpha reference is an 8-bit value. Quantize the comparison
    // so interpolation roundoff cannot punch holes in opaque (alpha=255) faces.
    if(floor(outColor.a*255.0+0.5)<floor(alpha.x*255.0+0.5)) discard;
    outColor.rgb=mix(outColor.rgb,fog.rgb,clamp(fog.a,0.0,1.0));
}

