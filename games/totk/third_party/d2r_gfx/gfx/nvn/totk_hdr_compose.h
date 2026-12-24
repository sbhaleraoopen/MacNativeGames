/* Exact shader layouts only: TOTK 1.4.3 and Breath of the Wild 1.9.0. Original SDR instructions remain in
 * the disabled branch. Algorithm references and license: LICENSE.renodx.
 * Scene grading controls follow the RenoDX neutral path; this is a Metal port.
 */
#pragma once
#import <Foundation/Foundation.h>
#define TOTK_HDR_COMPOSE_KEY "0ac9a54938974396134d911dc0f29c79ce43e3d8cd50b11ee8b85a48ead6d2a5-"
#define TOTK_HDR_POST_KEY "ac58fc18eda5f3878b16074dc28cd441644a66710f1b73954d39e57ac357561b-"
#define BOTW_HDR_COMPOSE_KEY "f7ee6fe10b925543e905dfc9437ce67dc21a118d465b03bb3c9eccafdf2e33c4-"   /* 1.9.0 (TAA_COMPOSE in nvn_obj.h) */
static NSString *totk_hdr_scene_msl(void) {
    return @"\n"
        "// The HDR functions take relaxed math (fast, keeping NaN and infinity): with the folded\n"
        "// matrices below, the BotW compose at 1080p went from 1.12 to 0.29 ms of GPU time. The\n"
        "// game's code after them goes back to the runtime's safe mode.\n"
        "#pragma METAL fp math_mode(relaxed)\n"
        "// Scene tone mapping: C1 extension of the original exponential toe, SDR hue /\n"
        "// purity donor in MacLeod-Boynton cone coordinates, authored saturation, then\n"
        "// RenoDX Neutwo in BT.2020. All operations precede any SDR clipping/quantization.\n"
        "float hdr_curve(float x) {\n"
        "    return x < 0.001 ? x * (1.0 - 0.5*x + x*x/6.0) : 1.0-exp(-x);\n"
        "}\n"
        "float hdr_extended(float x,float pivot) {\n"
        "    return x<=pivot ? hdr_curve(x) : hdr_curve(pivot)+exp(-pivot)*(x-pivot);\n"
        "}\n"
        "float3 hdr_2020(float3 c) {\n"
        "    return float3(dot(c,float3(0.627403896,0.329283038,0.043313066)),\n"
        "                  dot(c,float3(0.069097289,0.919540395,0.011362316)),\n"
        "                  dot(c,float3(0.016391439,0.088013308,0.895595253)));\n"
        "}\n"
        "float3 hdr_709(float3 c) {\n"
        "    return float3(dot(c,float3(1.660491002,-0.587641139,-0.072849863)),\n"
        "                  dot(c,float3(-0.124550475,1.132899897,-0.008349423)),\n"
        "                  dot(c,float3(-0.018150763,-0.100578898,1.118729661)));\n"
        "}\n"
        "// MacLeod-Boynton purity donor. The chain BT.709 -> BT.2020 -> XYZ -> Stockman-Sharpe\n"
        "// LMS (CIE 2006, as in RenoDX's MB model) and back is folded into one matrix each way,\n"
        "// and the gamut boundary's constants are precomputed (double precision).\n"
        "constant float3x3 hdr_709_lms=float3x3(float3(0.2896057763,0.09018375735,0.0155287402),float3(0.6972466439,0.7073490255,0.05360930734),float3(0.07637127901,0.1122031468,0.5097978304));\n"
        "constant float3x3 hdr_lms_709=float3x3(float3(4.96761965,-0.6196828801,-0.0861520031),float3(-4.922379529,2.051750652,-0.06581938376),float3(0.3391991818,-0.3587439852,1.988954483));\n"
        "// Distance to the BT.2020 nonnegative gamut boundary at fixed L+M, from the white point\n"
        "// along a unit MB direction. Purity relative to that boundary avoids RGB/HSV hue\n"
        "// interpolation artifacts. The BT.2020 white and the two axes are constants.\n"
        "float hdr_mb_radius(float2 direction) {\n"
        "    const float3 base=float3(0.5068527432,0.5068527431,0.506852743);\n"
        "    float3 delta=direction.x*float3(5.324485598,-1.773349934,-0.09122018381)+direction.y*float3(0.1808342948,-0.2838427127,1.755283912);\n"
        "    float3 bound=select(float3(1e10),base/max(-delta,float3(1e-12)),delta<-1e-12);\n"
        "    return max(min(bound.x,min(bound.y,bound.z)),1e-8);\n"
        "}\n"
        "float3 hdr_mb_donor(float3 target709,float3 donor709,float hueStrength,float purityStrength) {\n"
        "    float3 a=hdr_709_lms*target709;\n"
        "    float3 b=hdr_709_lms*donor709;\n"
        "    float at=a.x+a.y,bt=b.x+b.y;\n"
        "    if(at<=1e-7 || bt<=1e-7)return target709;\n"
        "    const float2 white=float2(0.5388978485,0.2934352378);\n"
        "    float2 ad=a.xz/at-white,bd=b.xz/bt-white;\n"
        "    float al=length(ad),bl=length(bd);\n"
        "    if(al<1e-8)return target709;\n"
        "    float3 donor=max(donor709,float3(0));\n"
        "    float chroma=(max(donor.r,max(donor.g,donor.b))-min(donor.r,min(donor.g,donor.b)))/max(max(donor.r,max(donor.g,donor.b)),1e-7);\n"
        "    float hueWeight=bl>1e-8?hueStrength*smoothstep(0.02,0.12,chroma):0.0;\n"
        "    float2 direction=mix(ad/al,bd/max(bl,1e-8),hueWeight);\n"
        "    float dl=length(direction);if(dl<1e-8)return target709;\n"
        "    direction/=dl;\n"
        "    float ap=al/hdr_mb_radius(ad/al),bp=bl>1e-8?bl/hdr_mb_radius(bd/bl):0.0;\n"
        "    float purity=clamp(mix(ap,bp,purityStrength),0.0,1.0);\n"
        "    float2 mb=white+direction*hdr_mb_radius(direction)*purity;\n"
        "    return hdr_lms_709*(float3(mb.x,1.0-mb.x,mb.y)*at);\n"
        "}\n"
        "float3 hdr_scene_map(float3 raw,float3 weights,float gradeWeight,float2 grade,float peak,float4 tone,float4 chroma,float4 art) {\n"
        "    raw=select(max(raw,float3(0)),float3(0),!isfinite(raw));\n"
        "    float y=dot(raw,weights),sdrY=hdr_curve(y);\n"
        "    float blend=sdrY*sdrY;\n"
        "    float3 donor=mix(raw*(y>1e-7?sdrY/y:1.0),float3(hdr_curve(raw.r),hdr_curve(raw.g),hdr_curve(raw.b)),blend);\n"
        "    float ey=hdr_extended(y,chroma.z);\n"
        "    float3 color=mix(raw*(y>1e-7?ey/y:1.0),float3(hdr_extended(raw.r,chroma.z),hdr_extended(raw.g,chroma.z),hdr_extended(raw.b,chroma.z)),blend);\n"
        "    color=hdr_mb_donor(color,clamp(donor,0.0,1.0),chroma.w,art.x);\n"
        "    // Evaluate the game's saturation on a bounded max-channel proxy, then\n"
        "    // restore the unclipped lighting range. This is RenoDX's grade separation.\n"
        "    float m=max(abs(color.r),max(abs(color.g),abs(color.b)));\n"
        "    float scale=rsqrt(1.0+m*m);\n"
        "    float3 proxy=color*scale;\n"
        "    float triangle=dot(proxy,float3(0.6666666865,gradeWeight,gradeWeight))-1.0;\n"
        "    float saturation=(1.0-triangle*triangle)*grade.y*art.y+grade.x;\n"
        "    float maxch=max(proxy.r,max(proxy.g,proxy.b));\n"
        "    color=(maxch+(proxy-maxch)*saturation)/scale;\n"
        "    float3 wide=max(hdr_2020(color),float3(0));\n"
        "    // RenoDX-style luminance grading, with neutral controls as the identity.\n"
        "    float lum=dot(wide,float3(0.262700212,0.677998072,0.059301717));\n"
        "    if(lum>0.0) {\n"
        "        float target=lum*tone.x,mid=0.18;\n"
        "        if(tone.y>1.0)target=max(target,mix(target,mid*pow(target/mid,tone.y),target));\n"
        "        else if(tone.y<1.0)target=min(target,target/(1.0+mid*pow(target/mid,2.0-tone.y)-target));\n"
        "        // Anchor the shadow adjustment at middle gray and keep black at zero.\n"
        "        if(tone.z!=1.0 && target<mid)target=mix(mid*pow(max(target/mid,0.0),1.0/tone.z),target,smoothstep(0.0,mid,target));\n"
        "        if(tone.w!=1.0)target=mid*pow(max(target/mid,0.0),tone.w);\n"
        "        wide*=target/lum;\n"
        "        wide=max(mix(float3(target),wide,chroma.x),float3(0));\n"
        "    }\n"
        "    // RenoDX Neutwo: p*x/sqrt(x*x+p*p), monotone with a finite display peak.\n"
        "    // Copyright (C) 2026 Carlos Lopez, MIT; see LICENSE.renodx.\n"
        "    float p=max(peak,0.25);\n"
        "    // Reciprocal form avoids x*x overflow at extreme user grading settings.\n"
        "    float3 q=wide/p,r=p/max(wide,float3(1e-20));\n"
        "    wide=p*select(q*rsqrt(float3(1)+q*q),rsqrt(float3(1)+r*r),wide>p);\n"
        "    return hdr_709(wide);\n"
        "}\n"
        "#pragma METAL fp math_mode(safe)\n";   /* safe: the runtime's mode (nvn_mtl.m); under TOTK_FAST_MATH=1 the game's
                                                  code in a twin still compiles safe, unlike its other shaders */
}
static NSString *totk_hdr_uniform(NSString *s) {
    if(![s containsString:@"[[buffer(0)]]"] || [s containsString:@"[[buffer(30)]]"])return nil;
    s=[s stringByReplacingOccurrencesOfString:@"using namespace metal;" withString:@"using namespace metal;\nstruct TotkHDRUniform { float4 display; float4 tone; float4 color; float4 art; };\n"];
    return [s stringByReplacingOccurrencesOfString:@"[[buffer(0)]]" withString:@"[[buffer(0)]], constant TotkHDRUniform& hdrConfig [[buffer(30)]]"];
}
static inline NSString *totk_hdr_compose_source(NSString *source) {
    NSString *anchor=@"    out.m_34.w = 0.0;";
    if(![source containsString:anchor] ||
       ![source containsString:@"float _69 = _63 + _57;"] ||
       ![source containsString:@"float _71 = _65 + _59;"] ||
       ![source containsString:@"float _73 = _67 + _61;"] ||
       ![source containsString:@"(*spvDescriptorSet0.fp_c3)._m0[0].y"])return nil;
    NSString *s=totk_hdr_uniform(source);if(!s)return nil;
    s=[s stringByReplacingOccurrencesOfString:@"using namespace metal;" withString:[@"using namespace metal;\n" stringByAppendingString:totk_hdr_scene_msl()]];
    NSString *body=@"    if (hdrConfig.display.x > 0.5) {\n"
      "        out.m_34.xyz = hdr_scene_map(float3(_63*hdrConfig.color.y+_57,_65*hdrConfig.color.y+_59,_67*hdrConfig.color.y+_61), float3(0.2989000082,(*spvDescriptorSet0.fp_c1)._m0[0].x,(*spvDescriptorSet0.fp_c1)._m0[0].y), (*spvDescriptorSet0.fp_c1)._m0[0].z, (*spvDescriptorSet0.fp_c3)._m0[0].xy, hdrConfig.display.y, hdrConfig.tone, hdrConfig.color, hdrConfig.art) * hdrConfig.display.z;\n    }\n";
    return [s stringByReplacingOccurrencesOfString:anchor withString:[body stringByAppendingString:anchor]];
}
/* Breath of the Wild 1.9.0's compose f7ee6fe1 (uking_pass_shader.sharcb, AGL hdr_compose) is the same tone map as
 * TOTK's: min(scene, 10000) + bloom, the 1-exp(-x) luminance / per-channel mix, the grade from c3[0].xy. Only the
 * translator's numbering differs: the scene is _63/_65/_71 (slot 0), the bloom _57/_59/_61 (slot 1), their sums
 * _67/_69/_75. The bloom setting scales the bloom texture. */
static inline NSString *botw_hdr_compose_source(NSString *source) {
    NSString *anchor=@"    out.m_34.w = 0.0;";
    if(![source containsString:anchor] ||
       ![source containsString:@"float _63 = precise::min(_49, 10000.0);"] ||
       ![source containsString:@"float _65 = precise::min(_51, 10000.0);"] ||
       ![source containsString:@"float _71 = precise::min(_53, 10000.0);"] ||
       ![source containsString:@"float _67 = _63 + _57;"] ||
       ![source containsString:@"float _69 = _65 + _59;"] ||
       ![source containsString:@"float _75 = _71 + _61;"] ||
       ![source containsString:@"float _73 = _67 * 0.29890000820159912109375;"] ||   /* the luma's red weight and */
       ![source containsString:@"float _145 = _133 * 0.666666686534881591796875;"] ||   /* the saturation term's 2/3, which the twin repeats */
       ![source containsString:@"(*spvDescriptorSet0.fp_c3)._m0[0].y"])return nil;
    NSString *s=totk_hdr_uniform(source);if(!s)return nil;
    s=[s stringByReplacingOccurrencesOfString:@"using namespace metal;" withString:[@"using namespace metal;\n" stringByAppendingString:totk_hdr_scene_msl()]];
    NSString *body=@"    if (hdrConfig.display.x > 0.5) {\n"
      "        out.m_34.xyz = hdr_scene_map(float3(_57*hdrConfig.color.y+_63,_59*hdrConfig.color.y+_65,_61*hdrConfig.color.y+_71), float3(0.2989000082,(*spvDescriptorSet0.fp_c1)._m0[0].x,(*spvDescriptorSet0.fp_c1)._m0[0].y), (*spvDescriptorSet0.fp_c1)._m0[0].z, (*spvDescriptorSet0.fp_c3)._m0[0].xy, hdrConfig.display.y, hdrConfig.tone, hdrConfig.color, hdrConfig.art) * hdrConfig.display.z;\n    }\n";
    return [s stringByReplacingOccurrencesOfString:anchor withString:[body stringByAppendingString:anchor]];
}
/* Ocarina of Time's compose 99d1ecbf: colour matrix(scene, slot 0) + pow(bloom, slot 1), times the exposure c3[3].z, then
 * x(2.51x+0.03)/(x(2.43x+0.59)+0.14) per channel, cut at 1 (Narkowicz's ACES fit). The twin draws the same up to the pivot;
 * above it the curve goes on along its tangent instead of flattening, and the shared shoulder bounds it to the display.
 * Lights are then pushed further (oot_light, oot_glow).
 * Hue and purity come from the SDR colour as in TOTK's; the game's saturation is in its matrix, so that step is left out. */
#define OOT_HDR_COMPOSE_KEY "99d1ecbf2947464bac4f9c0e3d25869a285691217cfd76e57e386f74a64e26f6-"
static inline NSString *oot_hdr_scene_msl(void) {
    NSString *s=totk_hdr_scene_msl();
    NSRange from=[s rangeOfString:@"    float y=dot(raw,weights),sdrY=hdr_curve(y);\n"], to=[s rangeOfString:@"    float3 wide=max(hdr_2020(color),float3(0));\n"];
    NSRange fn=[s rangeOfString:@"float3 hdr_scene_map(float3 raw,float3 weights,float gradeWeight,float2 grade,float peak,"];
    if(from.location==NSNotFound || to.location==NSNotFound || fn.location==NSNotFound || to.location<from.location)return nil;
    s=[s stringByReplacingCharactersInRange:NSMakeRange(from.location,to.location-from.location) withString:
        @"    float3 donor=clamp(oot_curve(raw),0.0,1.0);\n"
        "    float3 knee=float3(chroma.z);\n"
        "    float3 color=select(oot_curve(raw),oot_curve(knee)+oot_slope(knee)*(raw-knee),raw>knee);\n"
        "    // The SDR hue and purity only where the two curves part.\n"
        "    color=mix(color,hdr_mb_donor(color,donor,chroma.w,art.x),smoothstep(chroma.z,1.0,max(raw.r,max(raw.g,raw.b))));\n"
        "    color=oot_glow(color,art.z,light);\n"];
    return [s stringByReplacingCharactersInRange:fn withString:
        @"float3 oot_curve(float3 x) { return x*(2.51*x+0.03)/(x*(2.43*x+0.59)+0.14); }\n"
        "float3 oot_slope(float3 x) {\n"
        "    float3 d=x*(2.43*x+0.59)+0.14;\n"
        "    return ((5.02*x+0.03)*d-x*(2.51*x+0.03)*(4.86*x+0.59))/(d*d);\n"
        "}\n"
        "// The game lights its scenes for SDR: flames and lamps are only 1 to 3 times white, stars a third of it. Whatever\n"
        "// is above 0.55 is stretched a little; a light (oot_light: x a dot, y a larger one) far more, and the more the brighter\n"
        "// it is, so a gleam fades into its metal. The other two channels go with the brightest: the hue stays.\n"
        "float3 oot_glow(float3 c,float strength,float2 light) {\n"
        "    float m=max(c.r,max(c.g,c.b)),over=max(m-0.55,0.0),l=min(m,1.5);\n"
        "    return c*(1.0+strength*(0.7*over*sqrt(over)+max(3.0*light.x*sqrt(l),3.5*light.y*pow(l,1.2)))/max(m,0.02));\n"
        "}\n"
        "// The scene at uv, drawn as the compose draws it but without the bloom.\n"
        "float3 oot_color(texture2d<float> scene,sampler s,float2 uv,constant float4* c) {\n"
        "    float4 v=float4(scene.sample(s,uv,level(0)).xyz,1.0);\n"
        "    float3 x=min(max(float3(dot(v,c[0]),dot(v,c[1]),dot(v,c[2])),float3(0))*c[3].z,float3(100));\n"
        "    return select(oot_curve(x),oot_curve(float3(0.4))+oot_slope(float3(0.4))*(x-0.4),x>0.4);\n"
        "}\n"
        "float oot_max(float3 c) { return max(c.r,max(c.g,c.b)); }\n"
        "// Eight directions, the eight between them, six, the six between them.\n"
        "constant float2 oot_dir[28]={{1,0},{.70710678,.70710678},{0,1},{-.70710678,.70710678},{-1,0},{-.70710678,-.70710678},{0,-1},{.70710678,-.70710678},\n"
        "    {.92387953,.38268343},{.38268343,.92387953},{-.38268343,.92387953},{-.92387953,.38268343},{-.92387953,-.38268343},{-.38268343,-.92387953},{.38268343,-.92387953},{.92387953,-.38268343},\n"
        "    {1,0},{.5,.8660254},{-.5,.8660254},{-1,0},{-.5,-.8660254},{.5,-.8660254},{.8660254,.5},{0,1},{-.8660254,.5},{-.8660254,-.5},{0,-1},{.8660254,-.5}};\n"
        "// How much of a circle around the point is much darker than m, 0..1. It is 0 up to 2.8 of the 8 points: when the rest\n"
        "// cannot reach that, they are not read.\n"
        "float oot_far(texture2d<float> scene,sampler s,float2 uv,constant float4* c,float m,float2 radius,int first) {\n"
        "    float dark=0.0;\n"
        "    for(int i=0;i<8;i++){\n"
        "        dark+=smoothstep(1.2,3.0,m/max(oot_max(oot_color(scene,s,uv+radius*oot_dir[first+i],c)),0.02));\n"
        "        if(dark+float(7-i)<=2.8)return 0.0;\n"
        "    }\n"
        "    return smoothstep(0.35,0.9,dark/8.0);\n"
        "}\n"
        "// Is this point part of a light? x: a dot: on an even, clearly blue background a star; anywhere\n"
        "// else only when nearly white itself (a far lamp), or the grains of stone floors and walls and the links of chainmail\n"
        "// glitter (the blue of a floor at dusk was up to 2.9 times its red, a night sky's 4 to 14). y: a nearly white spot with\n"
        "// a much darker surrounding (a flame, Navi, a gleam), judged by the mean of the point's neighbourhood: judged by the\n"
        "// point alone, the gleam on a guard's armour had a torn edge that jumped as he breathed. A lit wall, a cloud and the\n"
        "// sky are neither. Most points are no light: each search ends at the first neighbour that settles it.\n"
        "float2 oot_light(texture2d<float> scene,sampler s,float2 uv,constant float4* c) {\n"
        "    float m=oot_max(oot_color(scene,s,uv,c));float2 light=float2(0);\n"
        "    const float2 line=float2(float(scene.get_height())/float(scene.get_width()),1.0)/1440.0;\n"
        "    if(m>0.12){\n"
        "        float top=0.02,sum=0.0;int i=0;\n"
        "        for(;i<8 && m>1.1*top;i++){float t=oot_max(oot_color(scene,s,uv+6.0*line*oot_dir[i],c));top=max(top,t);sum+=t;}\n"
        "        float3 ground=float3(0);\n"
        "        for(;i<16 && m>1.1*top;i++){float3 k=oot_color(scene,s,uv+20.0*line*oot_dir[i],c);float t=oot_max(k);top=max(top,t);sum+=t;ground+=k/8.0;}\n"
        "        if(m>1.1*top){\n"
        "            float sky=smoothstep(3.0,4.5,ground.b/max(ground.r,0.004))*smoothstep(0.12,0.25,ground.b);\n"
        "            float star=sky*smoothstep(1.1,1.4,m/top)*smoothstep(0.12,0.25,m)*(1.0-smoothstep(1.2,1.5,top*16.0/max(sum,0.02)));\n"
        "            light.x=max(star,smoothstep(1.4,2.0,m/top)*smoothstep(0.6,0.95,m));\n"
        "        }\n"
        "    }\n"
        "    if(m>0.2){\n"
        "        float mean=2.0*min(m,2.0);\n"
        "        for(int i=16;i<28;i++)mean+=min(oot_max(oot_color(scene,s,uv+(i<22?5.0:12.0)*line*oot_dir[i],c)),2.0);\n"
        "        mean/=14.0;\n"
        "        if(mean>0.45){\n"
        "            float far=oot_far(scene,s,uv,c,mean,80.0*line,0);\n"
        "            if(far<1.0)far=max(far,oot_far(scene,s,uv,c,mean,200.0*line,8));\n"
        "            light.y=far*smoothstep(0.45,1.25,mean);\n"
        "        }\n"
        "    }\n"
        "    return light;\n"
        "}\n"
        "float3 hdr_scene_map(float3 raw,float2 light,float peak,"];
}
static inline NSString *oot_hdr_compose_source(NSString *source) {
    NSString *anchor=@"    out.m_34.w = _80;";
    for(NSString *need in @[anchor, @"float2 _246 = float2(_57, _59);", @"float4 _72 = spvDescriptorSet0.fp_t_tcb_8.sample(",
        @"float _142 = _134 + _116;", @"float _146 = _136 + _128;", @"float _154 = _140 + _138;",
        @"float _144 = _142 * (*spvDescriptorSet0.fp_c3)._m0[3].z;",
        @"float _170 = fma(_144, 2.5099999904632568359375, 0.02999999932944774627685546875);",
        @"float _148 = fma(_144, 2.4300000667572021484375, 0.589999973773956298828125);",
        @"float _152 = fma(_144, _148, 0.14000000059604644775390625);",
        @"float _184 = _176 * _162;", @"float _186 = precise::clamp(_184, 0.0, 1.0);",
        @"    out.m_34.x = _186;", @"    out.m_34.y = _190;", @"    out.m_34.z = _194;"])
        if(![source containsString:need])return nil;
    NSString *msl=oot_hdr_scene_msl(), *s=totk_hdr_uniform(source);if(!s || !msl)return nil;
    s=[s stringByReplacingOccurrencesOfString:@"using namespace metal;" withString:[@"using namespace metal;\n" stringByAppendingString:msl]];
    NSString *body=@"    if (hdrConfig.display.x > 0.5) {\n"
      "        out.m_34.xyz = hdr_scene_map((float3(_134,_136,_140)+float3(_116,_128,_138)*hdrConfig.color.y)*(*spvDescriptorSet0.fp_c3)._m0[3].z,\n"
      "            hdrConfig.art.z > 0.0 ? oot_light(spvDescriptorSet0.fp_t_tcb_8, spvDescriptorSet0.fp_t_tcb_8Smplr, _246, (*spvDescriptorSet0.fp_c3)._m0) : float2(0), hdrConfig.display.y, hdrConfig.tone, hdrConfig.color, hdrConfig.art) * hdrConfig.display.z;\n    }\n";
    return [s stringByReplacingOccurrencesOfString:anchor withString:[body stringByAppendingString:anchor]];
}
/* EASU's 1/3.5 input and 3.5 output scaling are retained; its final SDR bounds
 * are removed, including negative extended-sRGB channels. Edge weights retain
 * their original clamps. */
static inline NSString *totk_hdr_post_source(NSString *source) {
    NSString *s=totk_hdr_uniform(source);if(!s)return nil;
    // The v9 translator emits precise::clamp where v8 emitted fast::clamp.
    NSString *ns = [s containsString:@"precise::clamp(_785, 0.0, 1.0)"] ? @"precise" : @"fast";
    for(NSString *v in @[@"_785",@"_789",@"_793"]) {
        NSString *old=[NSString stringWithFormat:@"%@::clamp(%@, 0.0, 1.0)",ns,v];
        if(![s containsString:old])return nil;
        s=[s stringByReplacingOccurrencesOfString:old withString:[NSString stringWithFormat:@"(hdrConfig.display.x > 0.5 ? %@ : %@)",v,old]];
    }
    return s;
}
/* Which shaders take an HDR twin in the game that is built: 1 the scene compose, 2 the postprocess whose SDR clamps are
 * lifted, 0 none. BotW 1.9.0 has no postprocess twin: its FXAA bd7ffdd4 has no clamp. Other BotW versions have none. */
static inline int hdr_twin_kind(NSString *key) {
#if defined(GAME_BOTW190)
    return [key hasPrefix:@BOTW_HDR_COMPOSE_KEY] ? 1 : 0;
#elif defined(GAME_BOTW)
    (void)key; return 0;
#elif defined(GAME_OOT)
    return [key hasPrefix:@OOT_HDR_COMPOSE_KEY] ? 1 : 0;
#else
    return [key hasPrefix:@TOTK_HDR_COMPOSE_KEY] ? 1 : [key hasPrefix:@TOTK_HDR_POST_KEY] ? 2 : 0;
#endif
}
static inline NSString *hdr_twin_source(int kind, NSString *source) {
#if defined(GAME_BOTW)
    return kind == 1 ? botw_hdr_compose_source(source) : nil;
#elif defined(GAME_OOT)
    return kind == 1 ? oot_hdr_compose_source(source) : nil;
#else
    return kind == 1 ? totk_hdr_compose_source(source) : totk_hdr_post_source(source);
#endif
}
